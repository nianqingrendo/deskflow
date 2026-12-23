/*
 * 封装 Windows 剪贴板读写，写入失败时释放未移交给系统的句柄。
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2002 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "platform/MSWindowsClipboardFacade.h"

#include "base/Log.h"

DWORD MSWindowsClipboardFacade::sequence() const
{
  return GetClipboardSequenceNumber();
}

bool MSWindowsClipboardFacade::open(HWND window)
{
  return OpenClipboard(window) != FALSE;
}

void MSWindowsClipboardFacade::close()
{
  if (!CloseClipboard())
    LOG_WARN("关闭 Windows 剪贴板失败，错误码 %lu", GetLastError());
}

bool MSWindowsClipboardFacade::clear()
{
  return EmptyClipboard() != FALSE;
}

bool MSWindowsClipboardFacade::available(UINT format) const
{
  return IsClipboardFormatAvailable(format) != FALSE;
}

HANDLE MSWindowsClipboardFacade::read(UINT format) const
{
  return GetClipboardData(format);
}

bool MSWindowsClipboardFacade::write(HANDLE win32Data, UINT win32Format)
{
  if (SetClipboardData(win32Format, win32Data) == nullptr) {
    LOG_WARN("写入 Windows 剪贴板格式 %u 失败，错误码 %lu", win32Format, GetLastError());
    GlobalFree(win32Data);
    return false;
  }
  return true;
}
