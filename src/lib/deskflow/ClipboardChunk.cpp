/*
 * 校验并重组带剪贴板标识和序号的数据块。
 * SPDX-FileCopyrightText: (C) 2015 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "deskflow/ClipboardChunk.h"

#include <limits>

#include <QString>

#include "base/Log.h"
#include "deskflow/ProtocolTypes.h"
#include "deskflow/ProtocolUtil.h"
#include "io/IStream.h"

namespace {

void clearCachedData(std::string &dataCached)
{
  dataCached.clear();
  dataCached.shrink_to_fit();
}

bool wouldExceed(size_t currentSize, size_t extraSize, size_t limit)
{
  return currentSize > limit || extraSize > limit - currentSize;
}

} // namespace

TransferState ClipboardChunk::assemble(
    deskflow::IStream *stream, std::string &dataCached, ClipboardID &id, uint32_t &sequence,
    ClipboardChunkAssemblyState &state, size_t maxDataSize
)
{
  using enum TransferState;
  uint8_t mark;
  std::string data;
  auto reset = [&]() {
    state = {};
    clearCachedData(dataCached);
  };
  auto isOversize = [&]() { return state.expectedSize > maxDataSize; };

  if (!ProtocolUtil::readf(stream, kMsgDClipboard + 4, &id, &sequence, &mark, &data)) {
    reset();
    return Error;
  }

  if (id >= kClipboardEnd) {
    LOG_ERR("clipboard chunk invalid id: %d", id);
    reset();
    return Error;
  }

  if (state.active && mark != ChunkType::DataStart && (id != state.channel || sequence != state.sequence)) {
    LOG_WARN("剪贴板块的通道或序号不一致，拒绝拼接");
    reset();
    return Error;
  }
  if (state.discarded && (mark == ChunkType::DataChunk || mark == ChunkType::DataEnd)) {
    if (mark == ChunkType::DataEnd)
      reset();
    else if (!dataCached.empty())
      clearCachedData(dataCached);
    return Discarded;
  }

  if (mark == ChunkType::DataStart) {
    bool ok = false;
    const auto expected = QString::fromStdString(data).toULongLong(&ok);
    if (!ok || expected > std::numeric_limits<size_t>::max()) {
      LOG_ERR("clipboard invalid size header: %s", data.c_str());
      reset();
      return Error;
    }

    clearCachedData(dataCached);
    state.expectedSize = static_cast<size_t>(expected);
    state.active = true;
    state.channel = id;
    state.sequence = sequence;
    state.discarded = false;

    if (isOversize()) {
      LOG_WARN("not receiving clipboard data, exceeds limit, size: %zu, limit: %zu", state.expectedSize, maxDataSize);
      return Oversize;
    }

    LOG_DEBUG("start receiving clipboard data, expected size=%zu", state.expectedSize);
    return Started;
  } else if (mark == ChunkType::DataChunk) {
    if (!state.active) {
      LOG_ERR("clipboard data chunk before start");
      reset();
      return Error;
    }

    // sender keeps streaming after an oversize start; drop silently, already logged at start
    if (isOversize()) {
      return Oversize;
    }

    if (wouldExceed(dataCached.size(), data.size(), state.expectedSize)) {
      LOG_ERR(
          "clipboard size exceeds declared, size: %zu, declared: %zu", dataCached.size() + data.size(),
          state.expectedSize
      );
      reset();
      return Error;
    }

    dataCached.append(data);
    return TransferState::InProgress;
  } else if (mark == ChunkType::DataEnd) {
    if (!state.active) {
      LOG_ERR("clipboard end chunk before start");
      reset();
      return Error;
    }

    // end of an oversize transfer: nothing was cached, so skip the size check; already logged at start
    if (isOversize()) {
      reset();
      return Oversize;
    }

    state.active = false;

    if (state.expectedSize != dataCached.size()) {
      LOG_ERR("corrupted clipboard data, expected size=%zu actual size=%zu", state.expectedSize, dataCached.size());
      reset();
      return Error;
    }
    return Finished;
  }

  LOG_ERR("unknown clipboard chunk mark");
  reset();
  return Error;
}
