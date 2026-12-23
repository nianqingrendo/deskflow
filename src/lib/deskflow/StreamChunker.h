/*
 * 每条连接只允许一次剪贴板发送，分块间让出事件循环并等待网络排空。
 * SPDX-FileCopyrightText: (C) 2013 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <string>

#include "deskflow/ClipboardTypes.h"

class IEventQueue;
namespace deskflow {
class IStream;
}

/// 持有正在传输的快照和每个独立通道的最新请求，所有状态只由事件线程访问。
class StreamChunker
{
public:
  static constexpr size_t chunkSize = 64 * 1024;

  /// 绑定存活期覆盖本对象的 stream 和 events。注册失败可抛出 std::bad_alloc。
  StreamChunker(deskflow::IStream *stream, IEventQueue *events);
  /// 注销两类事件并释放快照。无参数，不抛异常。
  ~StreamChunker();
  StreamChunker(const StreamChunker &) = delete;
  StreamChunker &operator=(const StreamChunker &) = delete;

  /// 提交通道 id、序号 sequence 的只读快照 data。无返回值，事件分配失败可抛出 std::bad_alloc。
  void sendClipboard(std::shared_ptr<const std::string> data, ClipboardID id, uint32_t sequence);
  /// 丢弃通道 id 尚未开始的快照，在途传输按原协议收尾。无返回值，不抛异常。
  void discardPending(ClipboardID id) noexcept;

private:
  /// 单个不可分割的协议传输。data 为空表示没有任务。
  struct Transfer {
    std::shared_ptr<const std::string> data;
    uint32_t sequence = 0;
  };

  /// 最多投递一个发送事件。无参数或返回值，分配失败可抛出 std::bad_alloc。
  void schedule();
  /// 写一块正文及必要的起止帧。无参数或返回值，流写入或内存分配异常向上传递。
  void sendNext();

  deskflow::IStream *const m_stream;
  IEventQueue *const m_events;
  std::array<Transfer, kClipboardEnd> m_pending{};
  Transfer m_active;
  ClipboardID m_id = kClipboardClipboard;
  size_t m_offset = 0;
  bool m_posted = false;
};
