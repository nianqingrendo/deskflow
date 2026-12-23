/*
 * Deskflow 共享键鼠的先进先出字节缓冲区，供网络和数据包分帧使用。
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2002 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

/// 单线程字节队列。由调用方同步访问，修改后须重新获取读取指针。
class StreamBuffer
{
public:
  /// 返回前 n 个字节的只读指针。零长度返回空指针，越界抛出 std::out_of_range。
  const void *peek(uint32_t n) const;

  /// 丢弃至多 n 个字节。无返回值，不抛异常。
  void pop(uint32_t n) noexcept;

  /// 追加外部 data 的 n 个字节，无返回值。非空写入缺少数据时抛出 std::invalid_argument，
  /// 容量越界抛出 std::length_error，内存不足抛出 std::bad_alloc。
  void write(const void *data, uint32_t n);

  /// 无参数，返回未读取字节数，不抛异常。
  uint32_t getSize() const noexcept;

private:
  static constexpr std::size_t kMaxRetainedBytes = 64 * 1024;
  std::vector<uint8_t> m_bytes;
  std::size_t m_head = 0;
};
