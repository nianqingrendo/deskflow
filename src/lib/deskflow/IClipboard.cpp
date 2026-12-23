/*
 * 各平台通用的剪贴板快照编解码与复制。
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2004 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "deskflow/IClipboard.h"

#include <array>
#include <cassert>
#include <vector>

bool IClipboard::unmarshall(IClipboard *clipboard, std::string_view data, Time time)
{
  assert(clipboard != nullptr);
  constexpr auto word = sizeof(uint32_t);
  constexpr auto header = 2 * word;
  if (data.size() < word)
    return false;

  const auto count = readUInt32(data.data());
  data.remove_prefix(word);
  if (count > data.size() / header)
    return false;

  // 先用视图校验全部正文。未知格式可跳过，截断或重复的已知格式不能覆盖原剪贴板。
  std::array<std::string_view, static_cast<std::size_t>(Format::TotalFormats)> formats{};
  bool usable = false;
  for (uint32_t i = 0; i < count; ++i) {
    if (data.size() < header)
      return false;
    const auto format = readUInt32(data.data());
    const auto size = readUInt32(data.data() + word);
    data.remove_prefix(header);
    if (size > data.size())
      return false;
    if (format < formats.size()) {
      if (formats[format].data() != nullptr)
        return false;
      formats[format] = data.substr(0, size);
      usable |= size != 0;
    }
    data.remove_prefix(size);
  }

  if (!usable || !data.empty() || !clipboard->open(time))
    return false;
  const bool writable = clipboard->empty();
  if (writable) {
    for (std::size_t i = 0; i < formats.size(); ++i) {
      if (!formats[i].empty())
        clipboard->add(static_cast<Format>(i), std::string(formats[i]));
    }
  }
  clipboard->close();
  return writable;
}

std::string IClipboard::marshall(const IClipboard *clipboard)
{
  // return data format:
  // 4 bytes => number of formats included
  // 4 bytes => format enum
  // 4 bytes => clipboard data size n
  // n bytes => clipboard data
  // back to the second 4 bytes if there is another format

  assert(clipboard != nullptr);

  std::string data;
  static const auto totalClipboardFormats = static_cast<int>(Format::TotalFormats);
  std::vector<std::string> formatData;
  formatData.resize(totalClipboardFormats);
  // FIXME -- use current time
  if (clipboard->open(0)) {

    // compute size of marshalled data
    uint32_t size = 4;
    uint32_t numFormats = 0;
    for (uint32_t format = 0; format != totalClipboardFormats; ++format) {
      if (clipboard->has(static_cast<IClipboard::Format>(format))) {
        ++numFormats;
        formatData[format] = clipboard->get(static_cast<IClipboard::Format>(format));
        size += 4 + 4 + (uint32_t)formatData[format].size();
      }
    }

    // allocate space
    data.reserve(size);

    // marshall the data
    writeUInt32(&data, numFormats);
    for (uint32_t format = 0; format != totalClipboardFormats; ++format) {
      if (clipboard->has(static_cast<IClipboard::Format>(format))) {
        writeUInt32(&data, format);
        writeUInt32(&data, (uint32_t)formatData[format].size());
        data += formatData[format];
      }
    }
    clipboard->close();
  }

  return data;
}

bool IClipboard::copy(IClipboard *dst, const IClipboard *src)
{
  assert(dst != nullptr);
  assert(src != nullptr);

  return copy(dst, src, src->getTime());
}

bool IClipboard::copy(IClipboard *dst, const IClipboard *src, Time time)
{
  assert(dst != nullptr);
  assert(src != nullptr);

  bool success = false;
  if (src->open(time)) {
    if (dst->open(time)) {
      if (dst->empty()) {
        for (int32_t format = 0; format != static_cast<int>(Format::TotalFormats); ++format) {
          auto eFormat = (IClipboard::Format)format;
          if (src->has(eFormat)) {
            dst->add(eFormat, src->get(eFormat));
          }
        }
        success = true;
      }
      dst->close();
    }
    src->close();
  }

  return success;
}

uint32_t IClipboard::readUInt32(const char *buf)
{
  const auto *ubuf = reinterpret_cast<const unsigned char *>(buf);
  return (static_cast<uint32_t>(ubuf[0]) << 24) | (static_cast<uint32_t>(ubuf[1]) << 16) |
         (static_cast<uint32_t>(ubuf[2]) << 8) | static_cast<uint32_t>(ubuf[3]);
}

void IClipboard::writeUInt32(std::string *buf, uint32_t v)
{
  *buf += static_cast<uint8_t>((v >> 24) & 0xff);
  *buf += static_cast<uint8_t>((v >> 16) & 0xff);
  *buf += static_cast<uint8_t>((v >> 8) & 0xff);
  *buf += static_cast<uint8_t>(v & 0xff);
}
