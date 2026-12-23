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
  /// 按 id 排队只读快照 data，不持有系统剪贴板。无返回值，分配失败可抛出 std::bad_alloc。
  void setClipboardSnapshot(ClipboardID id, const IClipboard *, const std::shared_ptr<const std::string> &data) override;
  bool recvClipboard() override;

private:
  IEventQueue *m_events;
  StreamChunker m_sender;
  std::string m_clipboardDataCached;
  ClipboardChunkAssemblyState m_clipboardChunkState;
};
