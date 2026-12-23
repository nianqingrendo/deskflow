/*
 * 声明剪贴板分块的接收和重组接口。
 * SPDX-FileCopyrightText: (C) 2015 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "deskflow/ClipboardTypes.h"
#include "deskflow/ProtocolTypes.h"

#include <cstddef>
#include <string>

namespace deskflow {
class IStream;
}

/// 当前连接上的单次重组状态，开始帧记录通道，易主后只消费剩余帧。
struct ClipboardChunkAssemblyState
{
  size_t expectedSize = 0;
  bool active = false;
  ClipboardID channel = kClipboardEnd;
  uint32_t sequence = 0;
  bool discarded = false;

  /// 当 id 对应的正文已开始接收时将其标记过期，不影响后续开始帧。无返回值，不抛异常。
  void discardIfActive(ClipboardID id) noexcept
  {
    if (active && channel == id)
      discarded = true;
  }
};

/// 在每个连接上重组一组完整的剪贴板帧。
class ClipboardChunk
{
public:
  static TransferState assemble(
      deskflow::IStream *stream, std::string &dataCached, ClipboardID &id, uint32_t &sequence,
      ClipboardChunkAssemblyState &state, size_t maxDataSize
  );

  static size_t getExpectedSize(const ClipboardChunkAssemblyState &state)
  {
    return state.expectedSize;
  }
};
