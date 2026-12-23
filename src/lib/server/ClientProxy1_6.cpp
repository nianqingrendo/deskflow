/*
 * 按协议 1.6 发送剪贴板快照并重组客户端发来的数据。
 * SPDX-FileCopyrightText: (C) 2015 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "server/ClientProxy1_6.h"

#include "base/IEventQueue.h"
#include "base/Log.h"
#include "deskflow/ClipboardChunk.h"
#include "deskflow/ProtocolUtil.h"
#include "deskflow/StreamChunker.h"
#include "io/IStream.h"
#include "server/Server.h"

//
// ClientProxy1_6
//

ClientProxy1_6::ClientProxy1_6(const std::string &name, deskflow::IStream *stream, Server *server, IEventQueue *events)
    : ClientProxy1_5(name, stream, server, events),
      m_events(events),
      m_sender(stream, events)
{
}

void ClientProxy1_6::invalidateClipboardTransfer(ClipboardID id) noexcept
{
  m_sender.discardPending(id);
  m_clipboardChunkState.discardIfActive(id);
}

void ClientProxy1_6::grabClipboard(ClipboardID id)
{
  invalidateClipboardTransfer(id);
  ClientProxy1_5::grabClipboard(id);
}

void ClientProxy1_6::setClipboardDirty(ClipboardID id, bool dirty)
{
  // 此处处理的是排队事件，新正文可能已开始接收，不能再标记接收状态。
  if (!dirty)
    m_sender.discardPending(id);
  ClientProxy1_5::setClipboardDirty(id, dirty);
}

void ClientProxy1_6::setClipboard(ClipboardID id, const IClipboard *clipboard)
{
  if (id < kClipboardEnd && m_clipboard[id].m_dirty && clipboard != nullptr) {
    setClipboardSnapshot(id, clipboard, std::make_shared<const std::string>(IClipboard::marshall(clipboard)));
  }
}

void ClientProxy1_6::setClipboardSnapshot(
    ClipboardID id, const IClipboard *, const std::shared_ptr<const std::string> &data
)
{
  // 空字符串代表尚未取得快照，正常的空剪贴板仍有格式计数字段。
  if (id >= kClipboardEnd || !m_clipboard[id].m_dirty || !data || data->empty()) {
    return;
  }
  LOG_DEBUG("向设备 %s 发送剪贴板 %d", getName().c_str(), id);
  m_sender.sendClipboard(data, id, 0);
  m_clipboard[id].m_dirty = false;
}

bool ClientProxy1_6::recvClipboard()
{
  // parse message
  ClipboardID id;
  uint32_t seq;

  auto r = ClipboardChunk::assemble(
      getStream(), m_clipboardDataCached, id, seq, m_clipboardChunkState, m_server->getMaximumClipboardSizeBytes()
  );

  if (r == TransferState::Started) {
    size_t size = ClipboardChunk::getExpectedSize(m_clipboardChunkState);
    LOG_DEBUG("receiving clipboard %d size=%zu", id, size);
  } else if (r == TransferState::Finished) {
    LOG(
        (CLOG_DEBUG "received client \"%s\" clipboard %d seqnum=%d, size=%zu", getName().c_str(), id, seq,
         m_clipboardDataCached.size())
    );
    const bool valid = m_clipboard[id].m_clipboard.unmarshall(m_clipboardDataCached, 0);
    std::string{}.swap(m_clipboardDataCached);
    if (!valid) {
      LOG_WARN("忽略客户端发送的空白或无效剪贴板 %d", id);
      return true;
    }
    m_clipboard[id].m_sequenceNumber = seq;

    // notify
    auto *info = new ClipboardInfo;
    info->m_id = id;
    info->m_sequenceNumber = seq;
    m_events->addEvent(Event(EventTypes::ClipboardChanged, getEventTarget(), info));
  } else if (r == TransferState::Error) {
    return false;
  }

  return true;
}
