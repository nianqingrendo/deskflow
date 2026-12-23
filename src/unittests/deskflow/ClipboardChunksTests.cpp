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

/// 单连接异步队列，用于逐轮观察键鼠与剪贴板事件的先后顺序。
class ClipboardQueue final : public MockEventQueue
{
public:
  /// 注册 type 的回调 handler，单流忽略目标。无返回值，复制失败抛出 std::bad_alloc。
  void addHandler(EventTypes type, void *, const EventHandler &handler) override
  {
    if (type == EventTypes::ClipboardSending)
      send = handler;
    if (type == EventTypes::StreamOutputFlushed)
      drained = handler;
  }

  /// 按 type 注销回调。无返回值，不抛异常。
  void removeHandler(EventTypes type, void *target) override
  {
    addHandler(type, target, {});
  }

  /// 保存待处理的 event。无返回值，分配失败抛出 std::bad_alloc。
  void addEvent(Event &&event) override
  {
    pending.push_back(std::move(event));
  }

  /// 处理一项任务并返回其类型，没有任务时返回 Unknown。回调异常向上传递。
  EventTypes step()
  {
    if (pending.empty())
      return EventTypes::Unknown;
    const Event event = std::move(pending.front());
    pending.pop_front();
    if (event.getType() == EventTypes::ClipboardSending && send)
      send(event);
    Event::deleteData(event);
    return event.getType();
  }

  EventHandler send;
  EventHandler drained;
  std::deque<Event> pending;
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
  /// 返回模拟网络的写入积压状态，无参数，不抛异常。
  bool hasPendingOutput() const override
  {
    return busy;
  }

  bool busy = false;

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

/// 按原来的字符串协议生成期望字节。输入 id、序号 seq、标志 mark 和正文 data，分配失败抛出 std::bad_alloc。
static std::string frame(ClipboardID id, uint32_t seq, uint8_t mark, const std::string &data)
{
  return "DCLP" + encodeClipboardMsg(id, seq, mark, data);
}

/// 提供空内容、完整块和跨块用例。无参数、返回值或显式异常。
void ClipboardChunksTests::sendOwnedChunks_data()
{
  constexpr auto chunkSize = static_cast<int>(StreamChunker::chunkSize);
  QTest::addColumn<int>("length");
  QTest::addColumn<int>("parts");
  QTest::newRow("empty") << 0 << 1;
  QTest::newRow("exact-block") << chunkSize << 1;
  QTest::newRow("partial-tail") << chunkSize + 1 << 2;
}

/// 对照旧协议，逐次检查含零字节的数据帧。无参数或返回值，分配失败抛出 std::bad_alloc。
void ClipboardChunksTests::sendOwnedChunks()
{
  QFETCH(int, length);
  QFETCH(int, parts);
  constexpr uint32_t sequence = 17;
  constexpr ClipboardID id = kClipboardClipboard;
  std::string source(length, 'X');
  if (!source.empty())
    source.back() = '\0';
  ClipboardQueue queue;
  BufferWriteStream stream;
  StreamChunker sender(&stream, &queue);
  sender.sendClipboard(std::make_shared<const std::string>(source), id, sequence);
  std::string expected = frame(id, sequence, ChunkType::DataStart, std::to_string(length));
  for (int i = 0; i < parts; ++i) {
    QCOMPARE(queue.pending.size(), 1U);
    QCOMPARE(queue.step(), EventTypes::ClipboardSending);
    expected += frame(id, sequence, ChunkType::DataChunk, source.substr(i * StreamChunker::chunkSize, StreamChunker::chunkSize));
    if (i == parts - 1)
      expected += frame(id, sequence, ChunkType::DataEnd, {});
    QCOMPARE(stream.str(), expected);
  }
  QVERIFY(queue.pending.empty());
}

/// 与旧版相同的 100 MiB 和一万次连续更新。无参数或返回值，分配失败抛出 std::bad_alloc。
void ClipboardChunksTests::backlogBeforeInput()
{
  constexpr size_t maxBytes = 100 * 1024 * 1024;
  constexpr uint32_t replacements = 10000;
  constexpr ClipboardID id = kClipboardClipboard;
  ClipboardQueue queue;
  BufferWriteStream stream;
  StreamChunker sender(&stream, &queue);
  auto data = std::make_shared<const std::string>(maxBytes, 'A');
  std::weak_ptr<const std::string> previous = data;
  sender.sendClipboard(std::move(data), id, 0);
  QCOMPARE(queue.pending.size(), 1U);
  for (uint32_t i = 1; i <= replacements; ++i)
    sender.sendClipboard(std::make_shared<const std::string>("B"), id, i);
  QVERIFY(previous.expired());
  QCOMPARE(queue.pending.size(), 1U);
  stream.busy = true;
  queue.step();
  QVERIFY(stream.str().empty());
  QVERIFY(queue.pending.empty());
  QVERIFY(queue.drained);
  stream.busy = false;
  const Event flushed(EventTypes::StreamOutputFlushed, &stream);
  queue.drained(flushed);
  queue.drained(flushed);
  QCOMPARE(queue.pending.size(), 1U);
  queue.step();
  QCOMPARE(stream.str(), frame(id, replacements, ChunkType::DataStart, "1") +
                         frame(id, replacements, ChunkType::DataChunk, "B") +
                         frame(id, replacements, ChunkType::DataEnd, {}));
  QVERIFY(queue.pending.empty());
}

/// 首个正文后先处理输入，旧传输收尾，再发送各通道最新快照。无参数或返回值，分配失败抛出 std::bad_alloc。
void ClipboardChunksTests::finishStartedTransferBeforeLatest()
{
  ClipboardQueue queue;
  BufferWriteStream stream;
  StreamChunker sender(&stream, &queue);
  constexpr ClipboardID id = kClipboardClipboard;
  constexpr ClipboardID selection = kClipboardSelection;
  constexpr uint32_t first = 1, skipped = 2, latest = 3;
  const std::string block(StreamChunker::chunkSize, 'A');
  sender.sendClipboard(std::make_shared<const std::string>(block + "Z"), id, first);
  queue.addEvent(Event(EventTypes::StreamInputReady, &stream));
  queue.step();
  const auto prefix = frame(id, first, ChunkType::DataStart, std::to_string(block.size() + 1)) +
                      frame(id, first, ChunkType::DataChunk, block);
  QCOMPARE(stream.str(), prefix);
  sender.sendClipboard(std::make_shared<const std::string>("B"), id, skipped);
  sender.sendClipboard(std::make_shared<const std::string>("C"), id, latest);
  sender.sendClipboard(std::make_shared<const std::string>("S"), selection, latest);
  QCOMPARE(queue.step(), EventTypes::StreamInputReady);
  stream.busy = true;
  queue.step();
  QVERIFY(queue.pending.empty());
  QCOMPARE(stream.str(), prefix);
  stream.busy = false;
  queue.drained(Event(EventTypes::StreamOutputFlushed, &stream));
  queue.step();
  queue.step();
  queue.step();
  QCOMPARE(stream.str(), prefix + frame(id, first, ChunkType::DataChunk, "Z") + frame(id, first, ChunkType::DataEnd, {}) +
                         frame(selection, latest, ChunkType::DataStart, "1") + frame(selection, latest, ChunkType::DataChunk, "S") +
                         frame(selection, latest, ChunkType::DataEnd, {}) + frame(id, latest, ChunkType::DataStart, "1") +
                         frame(id, latest, ChunkType::DataChunk, "C") + frame(id, latest, ChunkType::DataEnd, {}));
  QVERIFY(queue.pending.empty());
}

/// 已投递的空事件可安全执行，取消同通道待发项时保留在途帧及选择区。无参数和返回值，分配失败抛出 std::bad_alloc。
void ClipboardChunksTests::discardPendingPreservesActiveAndOtherChannel()
{
  ClipboardQueue queue;
  BufferWriteStream stream;
  StreamChunker sender(&stream, &queue);
  constexpr auto id = kClipboardClipboard;
  constexpr auto other = kClipboardSelection;
  constexpr uint32_t seq = 7;
  auto pending = std::make_shared<const std::string>("discard");
  sender.sendClipboard(pending, id, seq);
  sender.discardPending(id);
  queue.step();
  QVERIFY(stream.str().empty());
  QVERIFY(queue.pending.empty());

  const std::string block(StreamChunker::chunkSize, 'A');
  sender.sendClipboard(std::make_shared<const std::string>(block + "Z"), id, seq);
  queue.step();
  const auto prefix = stream.str();
  sender.sendClipboard(pending, id, seq);
  sender.sendClipboard(std::make_shared<const std::string>("S"), other, seq);
  sender.discardPending(id);
  sender.discardPending(kClipboardEnd);
  queue.step();
  queue.step();
  QCOMPARE(stream.str(), prefix + frame(id, seq, ChunkType::DataChunk, "Z") + frame(id, seq, ChunkType::DataEnd, {}) +
                         frame(other, seq, ChunkType::DataStart, "1") + frame(other, seq, ChunkType::DataChunk, "S") +
                         frame(other, seq, ChunkType::DataEnd, {}));
  QVERIFY(queue.pending.empty());
}

/// 仅丢弃当前通道在易主前开始的正文，同序号新正文仍可完成。无参数和返回值，分配失败抛出 std::bad_alloc。
void ClipboardChunksTests::discardIncomingUntilNextStart()
{
  MemoryStream stream;
  constexpr auto channel = kClipboardClipboard;
  constexpr uint32_t sequence = 7;
  constexpr auto limit = 2;
  for (const auto &part : {"A", "B"}) {
    stream.push(encodeClipboardMsg(channel, sequence, ChunkType::DataStart, "2"));
    stream.push(encodeClipboardMsg(channel, sequence, ChunkType::DataChunk, part));
    stream.push(encodeClipboardMsg(channel, sequence, ChunkType::DataChunk, part));
    stream.push(encodeClipboardMsg(channel, sequence, ChunkType::DataEnd, {}));
  }
  ClipboardChunkAssemblyState state;
  ClipboardID id = kClipboardEnd;
  uint32_t seq = 0;
  std::string cached;
  const auto next = [&] { return ClipboardChunk::assemble(&stream, cached, id, seq, state, limit); };
  QCOMPARE(next(), TransferState::Started);
  QCOMPARE(next(), TransferState::InProgress);
  state.discardIfActive(channel);
  QCOMPARE(next(), TransferState::Discarded);
  QCOMPARE(next(), TransferState::Discarded);
  QVERIFY(!state.active);
  QVERIFY(cached.empty());
  QCOMPARE(next(), TransferState::Started);
  state.discardIfActive(kClipboardSelection);
  QCOMPARE(next(), TransferState::InProgress);
  QCOMPARE(next(), TransferState::InProgress);
  QCOMPARE(next(), TransferState::Finished);
  QCOMPARE(cached, std::string("BB"));
}

/// 断线注销回调并释放仍在发送的快照。无参数或返回值，分配失败抛出 std::bad_alloc。
void ClipboardChunksTests::cancelOnDisconnect()
{
  ClipboardQueue queue;
  BufferWriteStream stream;
  auto data = std::make_shared<const std::string>(StreamChunker::chunkSize + 1, 'A');
  std::weak_ptr<const std::string> payload = data;
  {
    StreamChunker sender(&stream, &queue);
    sender.sendClipboard(std::move(data), kClipboardClipboard, 0);
    queue.step();
    QVERIFY(!payload.expired());
  }
  QVERIFY(payload.expired());
  QVERIFY(!queue.send && !queue.drained);
  const auto sent = stream.str().size();
  queue.step();
  QCOMPARE(stream.str().size(), sent);
}

/// 无效通道或空指针不得排队。无参数或返回值，分配失败抛出 std::bad_alloc。
void ClipboardChunksTests::rejectInvalidSnapshot()
{
  ClipboardQueue queue;
  BufferWriteStream stream;
  StreamChunker sender(&stream, &queue);
  sender.sendClipboard({}, kClipboardClipboard, 0);
  sender.sendClipboard(std::make_shared<const std::string>("A"), kClipboardEnd, 0);
  QVERIFY(queue.pending.empty());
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
  const uint8_t raw[]{0x00, 0x80, 0xff};
  ProtocolUtil::writef(
      &stream, "D%1i%2i%4i%1I%2I%4I%%%s%S%2i", byte, word, dword, &bytes, &words, &dwords, &text,
      static_cast<uint32_t>(sizeof(raw)), raw, tail
  );
  const auto expected = QByteArray::fromHex(
      "44 81 1234 89abcdef 00000002 ff00 00000002 01028000 00000001 11223344 25 00000003 410042 00000003 0080ff 5678"
  );
  QCOMPARE(QByteArray::fromStdString(stream.str()), expected);
}

/// 通道或序号变化时不能将两份数据拼成同一正文。无参数或返回值，分配失败抛出 std::bad_alloc。
void ClipboardChunksTests::rejectMixedClipboardFrames()
{
  constexpr uint32_t first = 7;
  constexpr size_t limit = 1;
  for (const bool switchChannel : {false, true}) {
    MemoryStream stream;
    stream.push(encodeClipboardMsg(kClipboardClipboard, first, ChunkType::DataStart, "1"));
    stream.push(encodeClipboardMsg(switchChannel ? kClipboardSelection : kClipboardClipboard,
                                   switchChannel ? first : first + 1, ChunkType::DataChunk, "A"));
    std::string cached;
    ClipboardID id = kClipboardEnd;
    uint32_t seq = 0;
    ClipboardChunkAssemblyState state;
    QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, limit), TransferState::Started);
    QCOMPARE(ClipboardChunk::assemble(&stream, cached, id, seq, state, limit), TransferState::Error);
    QVERIFY(!state.active && cached.empty());
  }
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
