/*
 * Deskflow 数据包编码、解析和网络字节序转换。
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2002 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "deskflow/ProtocolUtil.h"
#include "base/Log.h"
#include "deskflow/DeskflowException.h"
#include "deskflow/ProtocolTypes.h"
#include "io/IStream.h"
#include <array>
#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>
#include <vector>

//
// ProtocolUtil
//

namespace {

void writeInt(uint32_t Value, uint32_t Length, std::vector<uint8_t> &Buffer)
{
  switch (Length) {
  case 1:
    Buffer.push_back(static_cast<uint8_t>(Value & 0xffU));
    break;
  case 4:
    Buffer.push_back(static_cast<uint8_t>((Value >> 24U) & 0xffU));
    Buffer.push_back(static_cast<uint8_t>((Value >> 16U) & 0xffU));
    Buffer.push_back(static_cast<uint8_t>((Value >> 8U) & 0xffU));
    Buffer.push_back(static_cast<uint8_t>(Value & 0xffU));
    break;
  case 2:
    Buffer.push_back(static_cast<uint8_t>((Value >> 8U) & 0xffU));
    Buffer.push_back(static_cast<uint8_t>(Value & 0xffU));
    break;
  default:
    assert(0 && "invalid integer format length");
    return;
  }
}

template <typename T> void writeVectorInt(const std::vector<T> *VectorData, std::vector<uint8_t> &Buffer)
{
  if (VectorData) {
    const std::vector<T> &Vector = *VectorData;
    writeInt((uint32_t)Vector.size(), sizeof(uint32_t), Buffer);
    for (size_t i = 0; i < Vector.size(); ++i) {
      writeInt(Vector[i], sizeof(T), Buffer);
    }
  }
}

void writeString(const std::string *StringData, std::vector<uint8_t> &Buffer)
{
  const uint32_t len = (StringData != nullptr) ? (uint32_t)StringData->size() : 0;
  writeInt(len, sizeof(len), Buffer);
  if (len != 0) {
    Buffer.insert(Buffer.end(), StringData->begin(), StringData->end());
  }
}

} // namespace

void ProtocolUtil::writef(deskflow::IStream *stream, const char *fmt, ...)
{
  assert(stream != nullptr);
  assert(fmt != nullptr);
  LOG_VERBOSE("writef(%s)", fmt);

  // 常见键鼠消息只分配一次。只解析一次格式，以实际编码长度为准。
  constexpr size_t kInputMessageCapacity = 32;
  std::vector<uint8_t> buffer;
  buffer.reserve(kInputMessageCapacity);
  va_list args;
  va_start(args, fmt);
  try {
    writef(buffer, fmt, args);
  } catch (const std::bad_alloc &) {
    va_end(args);
    throw;
  } catch (const std::length_error &) {
    va_end(args);
    throw;
  }
  va_end(args);
  if (buffer.size() > (std::numeric_limits<uint32_t>::max)())
    throw std::length_error("消息超出协议允许的长度");
  if (!buffer.empty())
    stream->write(buffer.data(), static_cast<uint32_t>(buffer.size()));
}

bool ProtocolUtil::readf(deskflow::IStream *stream, const char *fmt, ...)
{
  bool result = false;

  if (stream && fmt) {
    LOG_VERBOSE("readf(%s)", fmt);
    va_list args;
    va_start(args, fmt);
    try {
      vreadf(stream, fmt, args);
      result = true;
    } catch (IOException &) {
      result = false;
    } catch (const std::bad_alloc &) {
      result = false;
    }
    va_end(args);
  }

  return result;
}

void ProtocolUtil::vreadf(deskflow::IStream *stream, const char *fmt, va_list args)
{
  assert(stream != nullptr);
  assert(fmt != nullptr);

  // begin scanning
  while (*fmt) {
    if (*fmt == '%') {
      // format specifier.  determine argument size.
      ++fmt;
      auto len = eatLength(&fmt);
      switch (*fmt) {
      case 'i': {
        void *destination = va_arg(args, void *);
        switch (len) {
        case 1:
          // 1 byte integer
          *static_cast<uint8_t *>(destination) = read1ByteInt(stream);
          break;
        case 2:
          // 2 byte integer
          *static_cast<uint16_t *>(destination) = read2BytesInt(stream);
          break;
        case 4:
          // 4 byte integer
          *static_cast<uint32_t *>(destination) = read4BytesInt(stream);
          break;
        default:
          // the length is wrong
          LOG_ERR("read: length to be read is wrong: '%d' should be 1,2, or 4", len);
          assert(false); // assert for debugging
          break;
        }
        break;
      }

      case 'I': {
        void *destination = va_arg(args, void *);
        switch (len) {
        case 1:
          // 1 byte integer
          readVector1ByteInt(stream, *static_cast<std::vector<uint8_t> *>(destination));
          break;
        case 2:
          // 2 byte integer
          readVector2BytesInt(stream, *static_cast<std::vector<uint16_t> *>(destination));
          break;
        case 4:
          // 4 byte integer
          readVector4BytesInt(stream, *static_cast<std::vector<uint32_t> *>(destination));
          break;
        default:
          // the length is wrong
          LOG_ERR("read: length to be read is wrong: '%d' should be 1,2, or 4", len);
          assert(false); // assert for debugging
          break;
        }
        break;
      }

      case 's': {
        std::string *destination = va_arg(args, std::string *);

        if (len > PROTOCOL_MAX_STRING_LENGTH) {
          LOG_ERR("read: string length exceeds maximum allowed size: %u", len);
          throw BadClientException("Too long message received");
        }

        readBytes(stream, len, destination);
        break;
      }

      case '%':
        assert(len == 0);
        break;

      default:
        assert(0 && "invalid format specifier");
      }

      // next format character
      ++fmt;
    } else {
      // read next character
      char buffer[1];
      read(stream, buffer, 1);

      // verify match
      if (buffer[0] != *fmt) {
        LOG_VERBOSE("readf: format mismatch: %c vs %c", *fmt, buffer[0]);
        throw XIOReadMismatch();
      }

      // next format character
      ++fmt;
    }
  }
}

void ProtocolUtil::writef(std::vector<uint8_t> &buffer, const char *fmt, va_list args)
{
  while (*fmt) {
    if (*fmt == '%') {
      // format specifier.  determine argument size.
      ++fmt;
      auto len = eatLength(&fmt);
      switch (*fmt) {
      case 'i': {
        const uint32_t v = va_arg(args, uint32_t);
        writeInt(v, len, buffer);
        break;
      }

      case 'I': {
        switch (len) {
        case 1: {
          // 1 byte integers
          const std::vector<uint8_t> *list = va_arg(args, const std::vector<uint8_t> *);
          writeVectorInt(list, buffer);
          break;
        }

        case 2: {
          // 2 byte integers
          const std::vector<uint16_t> *list = va_arg(args, const std::vector<uint16_t> *);
          writeVectorInt(list, buffer);
          break;
        }

        case 4: {
          // 4 byte integers
          const std::vector<uint32_t> *list = va_arg(args, const std::vector<uint32_t> *);
          writeVectorInt(list, buffer);
          break;
        }

        default:
          assert(0 && "invalid integer vector format length");
          return;
        }
        break;
      }

      case 's': {
        assert(len == 0);
        const std::string *src = va_arg(args, std::string *);
        writeString(src, buffer);
        break;
      }

      case 'S': {
        assert(len == 0);
        const uint32_t len = va_arg(args, uint32_t);
          const uint8_t *src = va_arg(args, const uint8_t *);
        writeInt(len, sizeof(len), buffer);
        if (len != 0)
          buffer.insert(buffer.end(), src, src + len);
        break;
      }

      case '%':
        assert(len == 0);
        buffer.push_back('%');
        break;

      default:
        assert(0 && "invalid format specifier");
      }

      // next format character
      ++fmt;
    } else {
      // copy regular character
      buffer.push_back(*fmt++);
    }
  }
}

uint32_t ProtocolUtil::eatLength(const char **pfmt)
{
  const char *fmt = *pfmt;
  constexpr uint32_t kDecimalBase = 10;
  uint32_t n = 0;
  while (*fmt >= '0' && *fmt <= '9')
    n = kDecimalBase * n + static_cast<uint32_t>(*fmt++ - '0');
  *pfmt = fmt;
  return n;
}

void ProtocolUtil::read(deskflow::IStream *stream, void *vbuffer, uint32_t count)
{
  assert(stream != nullptr);
  assert(vbuffer != nullptr);

  auto *buffer = static_cast<uint8_t *>(vbuffer);
  while (count > 0) {
    // read more
    uint32_t n = stream->read(buffer, count);

    // bail if stream has hungup
    if (n == 0) {
      LOG_VERBOSE("unexpected disconnect in readf(), %d bytes left", count);
      throw IOEndOfStreamException();
    }

    // prepare for next read
    buffer += n;
    count -= n;
  }
}

uint8_t ProtocolUtil::read1ByteInt(deskflow::IStream *stream)
{
  const uint32_t BufferSize = 1;
  std::array<uint8_t, 1> buffer = {};
  read(stream, buffer.data(), BufferSize);

  uint8_t Result = buffer[0];
  LOG_VERBOSE("readf: read 1 byte integer: %d (0x%x)", Result, Result);

  return Result;
}

uint16_t ProtocolUtil::read2BytesInt(deskflow::IStream *stream)
{
  const uint32_t BufferSize = 2;
  std::array<uint8_t, BufferSize> buffer = {};
  read(stream, buffer.data(), BufferSize);

  auto Result = static_cast<uint16_t>((static_cast<uint16_t>(buffer[0]) << 8) | static_cast<uint16_t>(buffer[1]));
  LOG_VERBOSE("readf: read 2 byte integer: %d (0x%x)", Result, Result);

  return Result;
}

uint32_t ProtocolUtil::read4BytesInt(deskflow::IStream *stream)
{
  const int BufferSize = 4;
  std::array<uint8_t, BufferSize> buffer = {};
  read(stream, buffer.data(), BufferSize);

  uint32_t Result = (static_cast<uint32_t>(buffer[0]) << 24) | (static_cast<uint32_t>(buffer[1]) << 16) |
                    (static_cast<uint32_t>(buffer[2]) << 8) | (static_cast<uint32_t>(buffer[3]));

  LOG_VERBOSE("readf: read 4 byte integer: %d (0x%x)", Result, Result);

  return Result;
}

void ProtocolUtil::readVector1ByteInt(deskflow::IStream *stream, std::vector<uint8_t> &destination)
{
  auto size = readVectorSize(stream);
  for (auto i = 0; i < size; ++i) {
    destination.push_back(read1ByteInt(stream));
  }
}

void ProtocolUtil::readVector2BytesInt(deskflow::IStream *stream, std::vector<uint16_t> &destination)
{
  auto size = readVectorSize(stream);
  for (auto i = 0; i < size; ++i) {
    destination.push_back(read2BytesInt(stream));
  }
}

void ProtocolUtil::readVector4BytesInt(deskflow::IStream *stream, std::vector<uint32_t> &destination)
{
  auto size = readVectorSize(stream);
  for (auto i = 0; i < size; ++i) {
    destination.push_back(read4BytesInt(stream));
  }
}

uint32_t ProtocolUtil::readVectorSize(deskflow::IStream *stream)
{
  auto size = read4BytesInt(stream);

  if (size > PROTOCOL_MAX_LIST_LENGTH) {
    LOG_ERR("readVectorSize: vector length exceeds maximum allowed size: %u", size);
    throw BadClientException("Too long message received");
  }

  return size;
}

void ProtocolUtil::readBytes(deskflow::IStream *stream, uint32_t len, std::string *destination)
{
  // read the string length
  uint8_t buffer[128];

  // when string length is 0, this implies that the size of the string is
  // variable and will be embedded in the stream.
  if (len == 0) {
    len = read4BytesInt(stream);
  }

  // use a fixed size buffer if its big enough
  const bool useFixed = (len <= sizeof(buffer));

  // allocate a buffer to read the data
  uint8_t *sBuffer = buffer;
  if (!useFixed) {
    try {
      sBuffer = new uint8_t[len];
    } catch (std::bad_alloc &exception) {
      // Added try catch due to GHSA-chfm-333q-gfpp
      LOG_ERR("bad alloc, unable to allocate memory %d bytes", len);
      LOG_DEBUG("bad_alloc detected: is there enough memory?");
      throw exception;
    }
  }

  // read the data
  try {
    read(stream, sBuffer, len);
  } catch (...) {
    if (!useFixed) {
      delete[] sBuffer;
    }
    throw;
  }

  LOG_VERBOSE("readf: read %d byte string", len);

  // save the data

  if (destination) {
    destination->assign((const char *)sBuffer, len);
  }

  // release the buffer
  if (!useFixed) {
    delete[] sBuffer;
  }
}

//
// XIOReadMismatch
//

QString XIOReadMismatch::getWhat() const throw()
{
  return format("XIOReadMismatch", "ProtocolUtil::readf() mismatch");
}
