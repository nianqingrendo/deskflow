/*
 * Deskflow 网络收发缓冲区。小包复用容量，大块剪贴板数据在读完后释放。
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2002 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "io/StreamBuffer.h"

#include <limits>
#include <stdexcept>

const void *StreamBuffer::peek(uint32_t n) const
{
  if (n > getSize())
    throw std::out_of_range("读取长度超过缓冲区的剩余字节数");
  return n == 0 ? nullptr : m_bytes.data() + m_head;
}

void StreamBuffer::pop(uint32_t n) noexcept
{
  if (n < getSize()) {
    m_head += n;
    return;
  }

  m_head = 0;
  if (m_bytes.capacity() > kMaxRetainedBytes)
    std::vector<uint8_t>().swap(m_bytes);
  else
    m_bytes.clear();
}

void StreamBuffer::write(const void *data, uint32_t n)
{
  if (n == 0)
    return;
  if (!data)
    throw std::invalid_argument("写入非空数据时指针不能为空");
  if (n > (std::numeric_limits<uint32_t>::max)() - getSize())
    throw std::length_error("缓冲区长度超出字节计数上限");

  // 连续读入超过小包容量后，一次预留一个剪贴板数据块和一个网络读缓冲区，避免反复扩容。
  constexpr std::size_t kChunkWithFrame = (512 + 4) * 1024;
  const auto pending = static_cast<std::size_t>(getSize()) + n;
  if (pending > kMaxRetainedBytes && pending <= kChunkWithFrame && m_bytes.capacity() < kChunkWithFrame)
    m_bytes.reserve(kChunkWithFrame);

  // 大图刚读完仍有少量键鼠事件积压时，也要能释放高水位容量。
  if (m_head >= kMaxRetainedBytes && pending <= kMaxRetainedBytes && m_bytes.capacity() > kMaxRetainedBytes) {
    std::vector<uint8_t> tail(m_bytes.begin() + m_head, m_bytes.end());
    tail.swap(m_bytes);
    m_head = 0;
  }

  // 只在尾部空间不足且已读部分至少占一半时搬移，避免每次短读后都复制剩余数据。
  if (n > m_bytes.capacity() - m_bytes.size() && m_head >= getSize() && m_head != 0) {
    m_bytes.erase(m_bytes.begin(), m_bytes.begin() + m_head);
    m_head = 0;
  }

  const auto *bytes = static_cast<const uint8_t *>(data);
  m_bytes.insert(m_bytes.end(), bytes, bytes + n);
}

uint32_t StreamBuffer::getSize() const noexcept
{
  return static_cast<uint32_t>(m_bytes.size() - m_head);
}
