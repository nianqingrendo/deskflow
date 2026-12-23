/*
 * 声明协议 1.6 的远程客户端代理和剪贴板分块收发接口。
 * SPDX-FileCopyrightText: (C) 2015 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "deskflow/ClipboardChunk.h"
#include "deskflow/StreamChunker.h"
#include "server/ClientProxy1_5.h"

#include <string>

class Server;
class IEventQueue;

//! Proxy for client implementing protocol version 1.6
class ClientProxy1_6 : public ClientProxy1_5
{
public:
  ClientProxy1_6(const std::string &name, deskflow::IStream *adoptedStream, Server *server, IEventQueue *events);
  ~ClientProxy1_6() override = default;

  void setClipboard(ClipboardID id, const IClipboard *clipboard) override;
  /// 通知对端通道 id 已经易主。无返回值，底层网络写入异常向上传递。
  void grabClipboard(ClipboardID id) override;
  /// 更新通道 id 的脏标记，清除时取消尚未开始的旧发送。无返回值，不抛业务异常。
  void setClipboardDirty(ClipboardID id, bool dirty) override;
  /// 按 id 排队只读快照 data，不持有系统剪贴板。无返回值，分配失败可抛出 std::bad_alloc。
  void setClipboardSnapshot(ClipboardID id, const IClipboard *, const std::shared_ptr<const std::string> &data) override;
  bool recvClipboard() override;

private:
  /// 终止通道 id 的排队发送并标记正在接收的正文过期。无返回值，不抛异常。
  void invalidateClipboardTransfer(ClipboardID id) noexcept override;
  IEventQueue *m_events;
  StreamChunker m_sender;
  std::string m_clipboardDataCached;
  ClipboardChunkAssemblyState m_clipboardChunkState;
};
