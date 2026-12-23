/*
 * 隔离 Windows 剪贴板系统调用，允许测试完全使用模拟接口。
 * SPDX-FileCopyrightText: (C) 2025 Deskflow Developers
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2002 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

/// Windows 操作只尝试一次，失败通过返回值报告。关闭失败记录日志，所有权约定见 write。
class IMSWindowsClipboardFacade
{
public:
  /// 无参数。读取系统剪贴板版本，无法取得时返回零。
  virtual DWORD sequence() const = 0;
  /// 尝试以 window 打开，成功返回 true。
  virtual bool open(HWND window) = 0;
  /// 关闭当前打开的剪贴板，无参数、无返回值。
  virtual void close() = 0;
  /// 尝试清空，成功返回 true，无参数。
  virtual bool clear() = 0;
  /// 查询系统是否提供 format 格式。
  virtual bool available(UINT format) const = 0;
  /// 返回指定 format 的借用句柄，仅在剪贴板打开期间可用，失败返回空。
  virtual HANDLE read(UINT format) const = 0;
  /// 接管 win32Data，按 win32Format 写入。失败时释放句柄并返回 false。
  virtual bool write(HANDLE win32Data, UINT win32Format) = 0;
  virtual ~IMSWindowsClipboardFacade() = default;
};
