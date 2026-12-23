/*
 * Windows 剪贴板读写，在复制和转换共享位图前检查其内存占用。
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2002 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <array>

#include <QScopeGuard>

#include "base/IEventQueue.h"
#include "base/Log.h"
#include "platform/MSWindowsClipboard.h"
#include "platform/MSWindowsClipboardBitmapConverter.h"
#include "platform/MSWindowsClipboardFacade.h"
#include "platform/MSWindowsClipboardHTMLConverter.h"
#include "platform/MSWindowsClipboardUTF16Converter.h"

//
// MSWindowsClipboard
//

UINT MSWindowsClipboard::s_ownershipFormat = 0;

MSWindowsClipboard::MSWindowsClipboard(HWND window, std::optional<uint64_t> bitmapReadLimit)
    : m_window(window),
      m_bitmapReadLimit(bitmapReadLimit),
      m_time(0),
      m_facade(new MSWindowsClipboardFacade()),
      m_deleteFacade(true)
{
  // add converters, most desired first
  m_converters.push_back(new MSWindowsClipboardUTF16Converter);
  m_converters.push_back(new MSWindowsClipboardBitmapConverter);
  m_converters.push_back(new MSWindowsClipboardHTMLConverter);
}

MSWindowsClipboard::MSWindowsClipboard(HWND window, IMSWindowsClipboardFacade &facade) : MSWindowsClipboard(window)
{
  setFacade(facade);
}

MSWindowsClipboard::~MSWindowsClipboard()
{
  cancelWrite();
  clearConverters();

  // dependency injection causes confusion over ownership, so we need
  // logic to decide whether or not we delete the facade. there must
  // be a more elegant way of doing this.
  if (m_deleteFacade)
    delete m_facade;
}

void MSWindowsClipboard::setFacade(IMSWindowsClipboardFacade &facade)
{
  cancelWrite();
  if (m_deleteFacade)
    delete m_facade;
  m_facade = &facade;
  m_deleteFacade = false;
}

bool MSWindowsClipboard::submit(const IClipboard &source, IEventQueue &events, std::optional<DWORD> grabSequence)
{
  // 系统序号先于消息更新。正文在本机复制后才到达时，直接拒绝，避免转换大图或取消较新的写入。
  const DWORD current = m_facade->sequence();
  if (grabSequence && *grabSequence != current)
    return false;

  cancelWrite();
  m_expectedSequence = current;
  if (!m_expectedSequence || !source.open(source.getTime()))
    return false;

  // 转换在取得 Windows 剪贴板锁之前完成，避免占用期间反复复制大图。
  {
    const auto closeSource = qScopeGuard([&source] { source.close(); });
    for (const auto *converter : m_converters) {
      const auto format = converter->getFormat();
      if (!source.has(format))
        continue;
      const auto data = source.get(format);
      if (data.empty())
        continue;
      Buffer handle(converter->fromIClipboard(data), &GlobalFree);
      if (handle)
        m_pending.emplace_back(converter->getWin32Format(), std::move(handle));
    }
  }
  if (m_pending.empty())
    return false;

  m_events = &events;
  return tryWrite();
}

void MSWindowsClipboard::stopRetry()
{
  if (m_retryTimer) {
    m_events->removeHandler(EventTypes::Timer, m_retryTimer);
    m_events->deleteTimer(m_retryTimer);
    m_retryTimer = nullptr;
  }
}

void MSWindowsClipboard::cancelWrite()
{
  ++m_generation;
  stopRetry();
  m_pending.clear();
  m_events = nullptr;
  m_retry = 0;
}

bool MSWindowsClipboard::tryWrite()
{
  // 每轮只尝试一次，不在键鼠事件线程上休眠。
  static constexpr std::array retrySeconds{0.020, 0.050, 0.100, 0.200, 0.400};
  if (!m_facade->open(m_window)) {
    if (m_retry < retrySeconds.size())
      m_retryTimer = m_events->newOneShotTimer(retrySeconds[m_retry++], nullptr);
    if (!m_retryTimer) {
      LOG_WARN("Windows 剪贴板持续被占用或无法安排重试，已放弃本次同步");
      cancelWrite();
      return false;
    }
    m_events->addHandler(EventTypes::Timer, m_retryTimer, [this, generation = m_generation](const Event &) {
      if (generation != m_generation)
        return;
      stopRetry();
      tryWrite();
    });
    return true;
  }

  const auto finish = qScopeGuard([this] {
    close();
    cancelWrite();
  });
  // 取得系统锁后再检查序号，防止等待期间本机刚复制的内容被旧请求覆盖。
  if (m_facade->sequence() != m_expectedSequence) {
    LOG_DEBUG("本机剪贴板已更新，放弃过期的远程内容");
    return false;
  }
  if (!empty())
    return false;

  // 一旦已清空，不能重放旧快照。尝试提交其余格式，失败由系统接口记录。
  bool success = true;
  for (auto &[format, handle] : m_pending) {
    if (!m_facade->write(handle.release(), format))
      success = false;
  }
  return success;
}

bool MSWindowsClipboard::emptyUnowned()
{
  LOG_DEBUG("empty clipboard");

  // empty the clipboard (and take ownership)
  if (!m_facade->clear()) {
    // unable to cause this in integ tests, but this error has never
    // actually been reported by users.
    LOG_WARN("failed to grab clipboard");
    return false;
  }

  return true;
}

bool MSWindowsClipboard::empty()
{
  // 预先分配标记。即便分配失败也保留用户的原剪贴板。
  constexpr SIZE_T markerBytes = 1;
  Buffer marker(GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, markerBytes), &GlobalFree);
  const auto format = getOwnershipFormat();
  if (!marker || !format) {
    LOG_WARN("无法创建 Windows 剪贴板所有权标记，错误码 %lu", GetLastError());
    return false;
  }
  return emptyUnowned() && m_facade->write(marker.release(), format);
}

void MSWindowsClipboard::add(Format format, const std::string &data)
{
  // exit early if there is no data to prevent spurious "failed to convert clipboard data" errors
  if (data.empty()) {
    LOG_DEBUG("not adding 0 bytes to clipboard format: %d", format);
    return;
  }
  bool isSucceeded = false;
  // convert data to win32 form
  for (ConverterList::const_iterator index = m_converters.begin(); index != m_converters.end(); ++index) {
    IMSWindowsClipboardConverter *converter = *index;

    // skip converters for other formats
    if (converter->getFormat() == format) {
      HANDLE win32Data = converter->fromIClipboard(data);
      if (win32Data != nullptr) {
        LOG_DEBUG("add %d bytes to clipboard format: %d", data.size(), format);
        isSucceeded = m_facade->write(win32Data, converter->getWin32Format());
        break;
      } else {
        LOG_DEBUG("failed to convert clipboard data to platform format");
      }
    }
  }

  if (!isSucceeded) {
    LOG_DEBUG("missed clipboard data convert for format: %d", format);
  }
}

bool MSWindowsClipboard::isBitmapWithinLimit(HGLOBAL bitmap, uint64_t maxBytes)
{
  const SIZE_T size = bitmap ? GlobalSize(bitmap) : 0;
  if (!size) {
    LOG_WARN("无法取得剪贴板位图大小，Windows 错误码 %lu", GetLastError());
    return false;
  }
  if (size > maxBytes) {
    LOG_WARN("跳过超限剪贴板位图，原始大小 %zu 字节，上限 %llu 字节", size, maxBytes);
    return false;
  }
  return true;
}

bool MSWindowsClipboard::open(Time time) const
{
  LOG_DEBUG("open clipboard");

  // 主机读取由服务器的单次定时器重试，不能在切屏或输入处理期间休眠。
  constexpr int secondaryAttempts = 5;
  constexpr int retryDelayMs = 5;
  const int attempts = m_bitmapReadLimit.has_value() ? 1 : secondaryAttempts;

  for (int i = 0; i < attempts; ++i) {
    if (m_facade->open(m_window)) {
      // 超限或读取失败仅屏蔽位图，保留同一份剪贴板内可共享的文本和 HTML。
      m_skipBitmap = m_bitmapReadLimit && m_facade->available(CF_DIB) &&
                     !isBitmapWithinLimit(m_facade->read(CF_DIB), *m_bitmapReadLimit);
      std::scoped_lock lock{m_mutex};
      m_time = time;
      return true;
    }

    if (i < attempts - 1) {
      LOG_DEBUG("打开剪贴板失败，重试 %d/%d，错误码 %lu", i + 1, attempts, GetLastError());
      Sleep(retryDelayMs);
    }
  }

  LOG_DEBUG("剪贴板暂时无法读取，共尝试 %d 次，错误码 %lu", attempts, GetLastError());
  return false;
}

void MSWindowsClipboard::close() const
{
  LOG_DEBUG("close clipboard");
  m_facade->close();
}

IClipboard::Time MSWindowsClipboard::getTime() const
{
  std::scoped_lock lock{m_mutex};
  return m_time;
}

bool MSWindowsClipboard::has(Format format) const
{
  if (format == Format::Bitmap && m_skipBitmap)
    return false;
  for (ConverterList::const_iterator index = m_converters.begin(); index != m_converters.end(); ++index) {
    IMSWindowsClipboardConverter *converter = *index;
    if (converter->getFormat() == format) {
      if (m_facade->available(converter->getWin32Format())) {
        return true;
      }
    }
  }
  return false;
}

std::string MSWindowsClipboard::get(Format format) const
{
  if (format == Format::Bitmap && m_skipBitmap)
    return {};
  // find the converter for the first clipboard format we can handle
  IMSWindowsClipboardConverter *converter = nullptr;
  for (ConverterList::const_iterator index = m_converters.begin(); index != m_converters.end(); ++index) {

    converter = *index;
    if (converter->getFormat() == format) {
      break;
    }
    converter = nullptr;
  }

  // if no converter then we don't recognize any formats
  if (converter == nullptr) {
    LOG_WARN("no converter for format %d", format);
    return std::string();
  }

  // get a handle to the clipboard data
  HANDLE win32Data = m_facade->read(converter->getWin32Format());
  if (win32Data == nullptr) {
    // nb: can't cause this using integ tests; this is only caused when
    // the selected converter returns an invalid format -- which you
    // cannot cause using public functions.
    return std::string();
  }

  // convert
  return converter->toIClipboard(win32Data);
}

void MSWindowsClipboard::clearConverters()
{
  for (ConverterList::iterator index = m_converters.begin(); index != m_converters.end(); ++index) {
    delete *index;
  }
  m_converters.clear();
}

bool MSWindowsClipboard::isOwnedByDeskflow()
{
  // create ownership format if we haven't yet
  if (s_ownershipFormat == 0) {
    s_ownershipFormat = RegisterClipboardFormat(TEXT("Deskflow Ownership"));
  }
  return (IsClipboardFormatAvailable(getOwnershipFormat()) != 0);
}

UINT MSWindowsClipboard::getOwnershipFormat()
{
  // create ownership format if we haven't yet
  if (s_ownershipFormat == 0) {
    s_ownershipFormat = RegisterClipboardFormat(TEXT("Deskflow Ownership"));
  }

  // return the format
  return s_ownershipFormat;
}
