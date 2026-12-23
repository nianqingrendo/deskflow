/*
 * 管理剪贴板的内存副本及其序列化长度，不访问系统剪贴板。
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2002 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "deskflow/Clipboard.h"

#include <algorithm>
#include <iterator>

#include "base/Log.h"

//
// Clipboard
//

Clipboard::Clipboard()
{
  open(0);
  empty();
  close();
}

bool Clipboard::empty()
{
  std::scoped_lock lock{m_mutex};
  if (!m_open) {
    LOG_WARN("cannot empty clipboard, not open");
    return false;
  }

  // 清除内容时一并归还位图等大对象占用的缓冲区，避免切换到短文本后仍保留峰值容量。
  for (int32_t index = 0; index < static_cast<int>(Format::TotalFormats); ++index) {
    std::string{}.swap(m_data[index]);
    m_added[index] = false;
  }

  // save time
  m_timeOwned = m_time;

  // we're the owner now
  m_owner = true;

  return true;
}

void Clipboard::add(Format format, const std::string &data)
{
  std::scoped_lock lock{m_mutex};
  if (!m_open) {
    LOG_WARN("cannot add to clipboard, not open");
    return;
  }

  if (!m_owner) {
    LOG_WARN("cannot add to clipboard, no owner");
    return;
  }

  const auto formatID = static_cast<int>(format);
  m_data[formatID] = data;
  m_added[formatID] = true;
}

bool Clipboard::open(Time time) const
{
  std::scoped_lock lock{m_mutex};
  if (m_open) {
    LOG_DEBUG("skipping clipboard open, already open");
    return true;
  }

  m_open = true;
  m_time = time;

  return true;
}

void Clipboard::close() const
{
  std::scoped_lock lock{m_mutex};
  if (!m_open) {
    LOG_WARN("clipboard is not open");
  }
  m_open = false;
}

Clipboard::Time Clipboard::getTime() const
{
  return m_timeOwned;
}

bool Clipboard::has(Format format) const
{
  std::scoped_lock lock{m_mutex};
  if (!m_open) {
    LOG_WARN("cannot check for clipboard format, not open");
    return false;
  }
  return m_added[static_cast<int>(format)];
}

std::string Clipboard::get(Format format) const
{
  std::scoped_lock lock{m_mutex};
  if (!m_open) {
    LOG_WARN("cannot get clipboard format, not open");
    return "";
  }
  return m_data[static_cast<int>(format)];
}

bool Clipboard::unmarshall(const std::string &data, Time time)
{
  return IClipboard::unmarshall(this, data, time);
}

bool Clipboard::prepareForTransfer(std::size_t maximumBytes)
{
  constexpr auto countBytes = sizeof(uint32_t);
  constexpr auto headerBytes = 2 * sizeof(uint32_t);
  std::scoped_lock lock{m_mutex};
  auto remaining = maximumBytes >= countBytes ? maximumBytes - countBytes : 0;
  bool usable = false;
  // 按协议的文本、HTML、位图顺序保留可用格式。大图超限时不影响较小的文本。
  for (int i = 0; i < static_cast<int>(Format::TotalFormats); ++i) {
    if (!m_added[i])
      continue;
    if (m_data[i].empty() || remaining < headerBytes || m_data[i].size() > remaining - headerBytes) {
      std::string{}.swap(m_data[i]);
      m_added[i] = false;
      continue;
    }
    remaining -= headerBytes + m_data[i].size();
    usable = true;
  }
  return usable;
}

std::string Clipboard::marshall() const
{
  // 直接从受锁保护的内存写入最终编码，避免复制全部图片后再逐项拼接。
  std::scoped_lock lock{m_mutex};
  std::string data;
  data.reserve(encodedSize());
  writeUInt32(&data, static_cast<uint32_t>(std::count(std::begin(m_added), std::end(m_added), true)));
  for (uint32_t index = 0; index < std::size(m_added); ++index) {
    if (m_added[index]) {
      writeUInt32(&data, index);
      writeUInt32(&data, static_cast<uint32_t>(m_data[index].size()));
      data.append(m_data[index]);
    }
  }
  return data;
}

std::size_t Clipboard::marshalledSize() const
{
  std::scoped_lock lock{m_mutex};
  return encodedSize();
}

std::size_t Clipboard::encodedSize() const noexcept
{
  // 与 IClipboard::marshall 一致，先写格式数，再逐项写格式编号、长度和原始字节。
  constexpr std::size_t formatCountBytes = sizeof(uint32_t);
  constexpr std::size_t formatHeaderBytes = sizeof(uint32_t) + sizeof(uint32_t);
  std::size_t size = formatCountBytes;
  for (int index = 0; index < static_cast<int>(Format::TotalFormats); ++index) {
    if (m_added[index]) {
      size += formatHeaderBytes + m_data[index].size();
    }
  }
  return size;
}
