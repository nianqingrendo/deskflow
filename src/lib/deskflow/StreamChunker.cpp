/*
 * 将剪贴板数据按顺序拆分为拥有独立内容的发送事件。
 * SPDX-FileCopyrightText: (C) 2013 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "deskflow/StreamChunker.h"

#include "base/Event.h"
#include "base/IEventQueue.h"
#include "base/Log.h"
#include "deskflow/ClipboardChunk.h"

static constexpr size_t g_chunkSize = 512 * 1024; // 每块最多 512 KiB。

/**
 * 向 events 中的 eventTarget 发送剪贴板 id、序号 sequence 及 data 的前 size 字节。
 * 无返回值。长度超出视图时记录错误且不入队，分配失败可抛出 std::bad_alloc。
 */
void StreamChunker::sendClipboard(
    const std::string_view &data, size_t size, ClipboardID id, uint32_t sequence, IEventQueue *events, void *eventTarget
)
{
  if (size > data.size()) {
    LOG_ERR("剪贴板发送长度超出数据范围，声明 %zu 字节，实际 %zu 字节", size, data.size());
    return;
  }

  auto *sizeMessage = ClipboardChunk::start(id, sequence, QString::number(size).toStdString());
  events->addEvent(Event(EventTypes::ClipboardSending, eventTarget, sizeMessage));

  // 空内容也保留开始、空数据和结束三个事件。视图只在同步构造数据块时借用。
  auto remaining = data.substr(0, size);
  do {
    const auto part = remaining.substr(0, g_chunkSize);
    auto *dataChunk = ClipboardChunk::data(id, sequence, part);
    events->addEvent(Event(EventTypes::ClipboardSending, eventTarget, dataChunk));
    remaining.remove_prefix(part.size());
  } while (!remaining.empty());

  auto *end = ClipboardChunk::end(id, sequence);
  events->addEvent(Event(EventTypes::ClipboardSending, eventTarget, end));

  LOG_DEBUG("已将 %zu 字节剪贴板数据加入发送队列", size);
}
