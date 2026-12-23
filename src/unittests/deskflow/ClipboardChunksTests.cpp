/*
 * 验证剪贴板分块、事件所有权、二进制编码和重组边界。
 * SPDX-FileCopyrightText: (C) 2025 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2015 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "ClipboardChunksTests.h"

#include "MockEventQueue.h"
#include "deskflow/ClipboardChunk.h"
#include "deskflow/ProtocolTypes.h"
#include "deskflow/ProtocolUtil.h"
#include "deskflow/StreamChunker.h"
#include "io/IStream.h"

#include <algorithm>
#include <cstring>
#include <deque>
#include <memory>
#include <vector>

namespace {

/** 接管异步发送事件的数据块，供源数据被改写后检查。无构造参数或额外异常。 */
class ClipboardQueue final : public MockEventQueue
{
public:
  /** 接收 event 并保存其数据对象，无返回值，容器分配失败抛出 std::bad_alloc。 */
  void addEvent(Event &&event) override
  {
    chunks.emplace_back(static_cast<ClipboardChunk *>(event.getDataObject()));
  }

  std::deque<std::unique_ptr<ClipboardChunk>> chunks;
};

class MemoryStream : public deskflow::IStream
{
public:
  void push(const std::string &bytes)
  {
    m_queue.push_back(bytes);
  }

  void close() override
  {
    m_queue.clear();
    m_inputShutdown = true;
  }

  uint32_t read(void *buffer, uint32_t n) override
  {
    if (m_inputShutdown || m_queue.empty() || n == 0) {
      return 0;
    }

    auto &front = m_queue.front();
    const size_t take = std::min(static_cast<size_t>(n), front.size());
    if (buffer != nullptr) {
      std::memcpy(buffer, front.data(), take);
    }

    front.erase(0, take);
    if (front.empty()) {
      m_queue.pop_front();
    }

    return static_cast<uint32_t>(take);
  }

  void write(const void *, uint32_t) override
  {
  }

  void flush() override
  {
  }

  void shutdownInput() override
  {
    close();
  }

  void shutdownOutput() override
  {
  }

  void *getEventTarget() const override
  {
    return const_cast<MemoryStream *>(this);
  }

  bool isReady() const override
  {
    return !m_inputShutdown && !m_queue.empty();
  }

  uint32_t getSize() const override
  {
    size_t total = 0;
    for (const auto &chunk : m_queue) {
      total += chunk.size();
    }
    return static_cast<uint32_t>(std::min<size_t>(total, UINT32_MAX));
  }

private:
  std::deque<std::string> m_queue;
  bool m_inputShutdown = false;
};

class BufferWriteStream : public deskflow::IStream
{
public:
  const std::string &str() const
  {
    return m_buffer;
  }

  void close() override
  {
    m_outputShutdown = true;
  }

  uint32_t read(void *, uint32_t) override
  {
    return 0;
  }

  void write(const void *buffer, uint32_t n) override
  {
    if (!m_outputShutdown && n != 0) {
      m_buffer.append(static_cast<const char *>(buffer), n);
    }
  }

  void flush() override
  {
  }

  void shutdownInput() override
  {
  }

  void shutdownOutput() override
  {
    m_outputShutdown = true;
  }

  void *getEventTarget() const override
  {
    return const_cast<BufferWriteStream *>(this);
  }

  bool isReady() const override
  {
    return false;
  }

  uint32_t getSize() const override
  {
    return 0;
  }

private:
  std::string m_buffer;
  bool m_outputShutdown = false;
};

std::string encodeClipboardMsg(ClipboardID id, uint32_t seq, uint8_t mark, const std::string &data)
{
  BufferWriteStream stream;
  auto payload = data;
  ProtocolUtil::writef(&stream, kMsgDClipboard + 4, id, seq, mark, &payload);
  return stream.str();
}

} // namespace

void ClipboardChunksTests::initTestCase()
{
  m_log.setFilter(LogLevel::Level::Debug);
}

/// 统计首个输入事件前的积压，只使用合成数据。无参数或返回值，分配失败抛出 std::bad_alloc。
void ClipboardChunksTests::backlogBeforeInput()
{
  constexpr size_t maxBytes = 100 * 1024 * 1024;
  constexpr uint32_t replacements = 10000;
  ClipboardQueue queue;
  const std::string data(maxBytes, 'A');
  StreamChunker::sendClipboard(data, data.size(), kClipboardClipboard, 0, &queue, this);
  qInfo() << "单份大剪贴板的待处理事件" << queue.chunks.size();
  const std::string small("B");
  for (uint32_t i = 1; i <= replacements; ++i)
    StreamChunker::sendClipboard(small, small.size(), kClipboardClipboard, i, &queue, this);
  qInfo() << "连续更新后的待处理事件" << queue.chunks.size();
  QVERIFY(queue.chunks.size() > 1);
}

void ClipboardChunksTests::startFormatData()
{
  ClipboardID id = 0;
  uint32_t sequence = 0;
  std::string mockDataSize("10");
  ClipboardChunk *chunk = ClipboardChunk::start(id, sequence, mockDataSize);
  uint32_t temp_m_chunk;
  memcpy(&temp_m_chunk, &(chunk->m_chunk[1]), 4);

  QCOMPARE(chunk->m_chunk[0], id);
  QCOMPARE(temp_m_chunk, sequence);
  QCOMPARE(chunk->m_chunk[5], ChunkType::DataStart);
  QCOMPARE(chunk->m_chunk[6], '1');
  QCOMPARE(chunk->m_chunk[7], '0');
  QCOMPARE(chunk->m_chunk[8], '\0');
  delete chunk;
}

void ClipboardChunksTests::formatDataChunk()
{
  ClipboardID id = 0;
  uint32_t sequence = 1;
  uint32_t temp_m_chunk;
  std::string mockData("mock data");
  ClipboardChunk *chunk = ClipboardChunk::data(id, sequence, mockData);
  memcpy(&temp_m_chunk, &chunk->m_chunk[1], 4);

  QCOMPARE(chunk->m_chunk[0], id);
  QCOMPARE(temp_m_chunk, sequence);
  QCOMPARE(chunk->m_chunk[5], ChunkType::DataChunk);
  QCOMPARE(chunk->m_chunk[6], 'm');
  QCOMPARE(chunk->m_chunk[7], 'o');
  QCOMPARE(chunk->m_chunk[8], 'c');
  QCOMPARE(chunk->m_chunk[9], 'k');
  QCOMPARE(chunk->m_chunk[10], ' ');
  QCOMPARE(chunk->m_chunk[11], 'd');
  QCOMPARE(chunk->m_chunk[12], 'a');
  QCOMPARE(chunk->m_chunk[13], 't');
  QCOMPARE(chunk->m_chunk[14], 'a');
  QCOMPARE(chunk->m_chunk[15], '\0');

  delete chunk;
}

/** 提供空内容、完整块和跨块用例。无参数、返回值或显式异常。 */
void ClipboardChunksTests::sendOwnedChunks_data()
{
  constexpr int chunkSize = 512 * 1024;
  QTest::addColumn<int>("length");
  QTest::addColumn<int>("parts");
  QTest::newRow("empty") << 0 << 1;
  QTest::newRow("exact-block") << chunkSize << 1;
  QTest::newRow("partial-tail") << chunkSize + 1 << 2;
}

/** 按 QtTest 的 length 和 parts 校验入队副本、有效前缀与三种帧。无返回值或显式异常。 */
void ClipboardChunksTests::sendOwnedChunks()
{
  QFETCH(int, length);
  QFETCH(int, parts);
  constexpr uint32_t sequence = 17;
  constexpr auto payloadOffset = s_clipboardChunkMetaSize - 1;
  constexpr auto markerOffset = payloadOffset - 1;
  constexpr auto framingChunks = 2;
  std::string source(length, 'X');
  if (!source.empty())
    source.back() = '\0';
  const auto expected = source;
  source.append("unused");
  const auto view = length == 0 ? std::string_view{} : std::string_view(source);
  ClipboardQueue queue;
  StreamChunker::sendClipboard(view, length, kClipboardClipboard, sequence, &queue, this);
  std::fill(source.begin(), source.end(), 'Y');

  QCOMPARE(queue.chunks.size(), static_cast<size_t>(parts + framingChunks));
  const auto &start = queue.chunks.front();
  QCOMPARE(start->m_chunk[markerOffset], ChunkType::DataStart);
  QCOMPARE(std::string(start->m_chunk + payloadOffset, start->m_dataSize), std::to_string(length));
  QCOMPARE(queue.chunks.back()->m_chunk[markerOffset], ChunkType::DataEnd);
  std::string actual;
  for (int i = 1; i <= parts; ++i) {
    const auto &chunk = queue.chunks.at(i);
    QCOMPARE(chunk->m_chunk[markerOffset], ChunkType::DataChunk);
    actual.append(chunk->m_chunk + payloadOffset, chunk->m_dataSize);
    QCOMPARE(chunk->m_chunk[payloadOffset + chunk->m_dataSize], '\0');
  }
  QCOMPARE(actual, expected);
}

/** 声明长度大于视图时不得发送部分消息。无参数、返回值或显式异常。 */
void ClipboardChunksTests::sendRejectsLengthBeyondView()
{
  constexpr std::string_view data = "abc";
  ClipboardQueue queue;
  StreamChunker::sendClipboard(data, data.size() + 1, kClipboardClipboard, 0, &queue, this);
  QVERIFY(queue.chunks.empty());
}

/** 逐字节验证整数、数组、转义符、含零字符串和原始数据后的字段。无参数、返回值或显式异常。 */
void ClipboardChunksTests::writeProtocolFormats()
{
  BufferWriteStream stream;
  ProtocolUtil::writef(&stream, "");
  QVERIFY(stream.str().empty());

  constexpr uint32_t byte = 0x81, word = 0x1234, dword = 0x89abcdef, tail = 0x5678;
  const std::vector<uint8_t> bytes{0xff, 0x00};
  const std::vector<uint16_t> words{0x0102, 0x8000};
  const std::vector<uint32_t> dwords{0x11223344};
  std::string text{'A', '\0', 'B'};
  uint8_t raw[]{0x00, 0x80, 0xff};
  ProtocolUtil::writef(
      &stream, "D%1i%2i%4i%1I%2I%4I%%%s%S%2i", byte, word, dword, &bytes, &words, &dwords, &text,
      static_cast<uint32_t>(sizeof(raw)), raw, tail
  );
  const auto expected = QByteArray::fromHex(
      "44 81 1234 89abcdef 00000002 ff00 00000002 01028000 00000001 11223344 25 00000003 410042 00000003 0080ff 5678"
  );
  QCOMPARE(QByteArray::fromStdString(stream.str()), expected);
}

void ClipboardChunksTests::endFormatData()
{
  ClipboardID id = 1;
  uint32_t sequence = 1;
  uint32_t temp_m_chunk;
  ClipboardChunk *chunk = ClipboardChunk::end(id, sequence);
  memcpy(&temp_m_chunk, &chunk->m_chunk[1], 4);

  QCOMPARE(chunk->m_chunk[0], id);
  QCOMPARE(temp_m_chunk, sequence);
  QCOMPARE(chunk->m_chunk[5], ChunkType::DataEnd);
  QCOMPARE(chunk->m_chunk[6], '\0');

  delete chunk;
}

void ClipboardChunksTests::assembleAllowsDataAtExpectedSizeAndLimit()
{
  MemoryStream stream;
  stream.push(encodeClipboardMsg(0, 7, ChunkType::DataStart, "4"));
  stream.push(encodeClipboardMsg(0, 7, ChunkType::DataChunk, "AB"));
  stream.push(encodeClipboardMsg(0, 7, ChunkType::DataChunk, "CD"));
  stream.push(encodeClipboardMsg(0, 7, ChunkType::DataEnd, ""));

  std::string cached;
  ClipboardID id = kClipboardEnd;
  uint32_t seq = 0;
  ClipboardChunkAssemblyState state;

  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::Started);
  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::InProgress);
  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::InProgress);
  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::Finished);

  QCOMPARE(cached, std::string("ABCD"));
  QCOMPARE(id, static_cast<ClipboardID>(0));
  QCOMPARE(seq, static_cast<uint32_t>(7));
  QCOMPARE(ClipboardChunk::getExpectedSize(state), static_cast<size_t>(4));
  QVERIFY(!state.active);
}

void ClipboardChunksTests::assembleRejectsDataBeyondExpectedSize()
{
  MemoryStream stream;
  stream.push(encodeClipboardMsg(0, 7, ChunkType::DataStart, "1"));
  stream.push(encodeClipboardMsg(0, 7, ChunkType::DataChunk, "AA"));

  std::string cached;
  ClipboardID id = kClipboardEnd;
  uint32_t seq = 0;
  ClipboardChunkAssemblyState state;

  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 1024), TransferState::Started);
  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 1024), TransferState::Error);
  QVERIFY(cached.empty());
  QCOMPARE(ClipboardChunk::getExpectedSize(state), static_cast<size_t>(0));
  QVERIFY(!state.active);
}

void ClipboardChunksTests::assembleRefusesExpectedSizeBeyondLimit()
{
  MemoryStream stream;
  stream.push(encodeClipboardMsg(0, 7, ChunkType::DataStart, "8"));

  std::string cached;
  ClipboardID id = kClipboardEnd;
  uint32_t seq = 0;
  ClipboardChunkAssemblyState state;

  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::Oversize);
  QVERIFY(cached.empty());
}

void ClipboardChunksTests::assembleDiscardsOversizeTransferThenAcceptsNext()
{
  MemoryStream stream;
  stream.push(encodeClipboardMsg(0, 7, ChunkType::DataStart, "8"));
  stream.push(encodeClipboardMsg(0, 7, ChunkType::DataChunk, "ABCD"));
  stream.push(encodeClipboardMsg(0, 7, ChunkType::DataChunk, "EFGH"));
  stream.push(encodeClipboardMsg(0, 7, ChunkType::DataEnd, ""));
  stream.push(encodeClipboardMsg(0, 8, ChunkType::DataStart, "4"));
  stream.push(encodeClipboardMsg(0, 8, ChunkType::DataChunk, "WXYZ"));
  stream.push(encodeClipboardMsg(0, 8, ChunkType::DataEnd, ""));

  std::string cached;
  ClipboardID id = kClipboardEnd;
  uint32_t seq = 0;
  ClipboardChunkAssemblyState state;

  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::Oversize);
  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::Oversize);
  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::Oversize);
  QVERIFY(cached.empty());
  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::Oversize);
  QVERIFY(cached.empty());
  QVERIFY(!state.active);

  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::Started);
  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::InProgress);
  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::Finished);
  QCOMPARE(cached, std::string("WXYZ"));
  QCOMPARE(seq, static_cast<uint32_t>(8));
}

void ClipboardChunksTests::assembleAcceptsStartDuringOversizeTransfer()
{
  MemoryStream stream;
  stream.push(encodeClipboardMsg(0, 7, ChunkType::DataStart, "8"));
  stream.push(encodeClipboardMsg(0, 7, ChunkType::DataChunk, "ABCD"));
  stream.push(encodeClipboardMsg(0, 8, ChunkType::DataStart, "4"));
  stream.push(encodeClipboardMsg(0, 8, ChunkType::DataChunk, "WXYZ"));
  stream.push(encodeClipboardMsg(0, 8, ChunkType::DataEnd, ""));

  std::string cached;
  ClipboardID id = kClipboardEnd;
  uint32_t seq = 0;
  ClipboardChunkAssemblyState state;

  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::Oversize);
  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::Oversize);
  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::Started);
  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::InProgress);
  QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, 4), TransferState::Finished);
  QCOMPARE(cached, std::string("WXYZ"));
}

QTEST_MAIN(ClipboardChunksTests)
