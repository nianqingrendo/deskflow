/*
 * 按连接调度剪贴板传输，保留原有 DCLP 帧格式，避免挤占键鼠事件队列。
 * SPDX-FileCopyrightText: (C) 2013 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "deskflow/StreamChunker.h"

#include <string_view>
#include <utility>

#include "base/IEventQueue.h"
#include "deskflow/ProtocolTypes.h"
#include "deskflow/ProtocolUtil.h"
#include "io/IStream.h"

namespace {

// %S 与接收端 %s 的线上格式完全相同，直接编码快照切片，省去中转字符串和事件数据副本。
constexpr char kClipboardBytes[] = "DCLP%1i%4i%1i%S";

/// 把 id、sequence、mark 和有界 data 编码到 stream。无返回值，写入或分配异常向上传递。
void writeFrame(deskflow::IStream *stream, ClipboardID id, uint32_t sequence, uint32_t mark, std::string_view data)
{
  ProtocolUtil::writef(
      stream, kClipboardBytes, static_cast<uint32_t>(id), sequence, mark, static_cast<uint32_t>(data.size()),
      reinterpret_cast<const uint8_t *>(data.data())
  );
}

} // namespace

StreamChunker::StreamChunker(deskflow::IStream *stream, IEventQueue *events) : m_stream(stream), m_events(events)
{
  m_events->addHandler(EventTypes::ClipboardSending, this, [this](const Event &) { sendNext(); });
  m_events->addHandler(EventTypes::StreamOutputFlushed, m_stream->getEventTarget(), [this](const Event &) {
    schedule();
  });
}

StreamChunker::~StreamChunker()
{
  m_events->removeHandler(EventTypes::StreamOutputFlushed, m_stream->getEventTarget());
  m_events->removeHandler(EventTypes::ClipboardSending, this);
}

void StreamChunker::sendClipboard(std::shared_ptr<const std::string> data, ClipboardID id, uint32_t sequence)
{
  if (id >= kClipboardEnd || !data)
    return;
  m_pending[id] = {std::move(data), sequence};
  schedule();
}

void StreamChunker::discardPending(ClipboardID id) noexcept
{
  if (id < kClipboardEnd)
    m_pending[id] = {};
}

void StreamChunker::schedule()
{
  if (m_posted || (!m_active.data && !m_pending[kClipboardClipboard].data && !m_pending[kClipboardSelection].data))
    return;
  if (m_stream->hasPendingOutput())
    return;

  m_posted = true;
  m_events->addEvent(Event(EventTypes::ClipboardSending, this));
}

void StreamChunker::sendNext()
{
  if (!std::exchange(m_posted, false) || m_stream->hasPendingOutput())
    return;

  if (!m_active.data) {
    // 两个独立通道轮流选择，保持每个开始帧到结束帧连续。
    if (!m_pending[m_id].data)
      m_id = (m_id + 1) % kClipboardEnd;
    // 事件投递后，所有待发快照都可能随剪贴板易主而取消。
    if (!m_pending[m_id].data)
      return;
    m_active = std::move(m_pending[m_id]);
    m_offset = 0;
    writeFrame(m_stream, m_id, m_active.sequence, ChunkType::DataStart, std::to_string(m_active.data->size()));
  }

  const auto bytes = std::string_view(*m_active.data).substr(m_offset, chunkSize);
  writeFrame(m_stream, m_id, m_active.sequence, ChunkType::DataChunk, bytes);
  m_offset += bytes.size();
  if (m_offset == m_active.data->size()) {
    writeFrame(m_stream, m_id, m_active.sequence, ChunkType::DataEnd, {});
    m_active = {};
    m_id = (m_id + 1) % kClipboardEnd;
  }
  schedule();
}
