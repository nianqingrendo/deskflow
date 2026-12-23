/*
 * 声明单次 Windows 剪贴板系统调用，参数和返回值遵循 IMSWindowsClipboardFacade。
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2002 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "platform/IMSWindowsClipboardFacade.h"

class MSWindowsClipboardFacade : public IMSWindowsClipboardFacade
{
public:
  DWORD sequence() const override;
  bool open(HWND window) override;
  void close() override;
  bool clear() override;
  bool available(UINT format) const override;
  HANDLE read(UINT format) const override;
  bool write(HANDLE win32Data, UINT win32Format) override;
};
