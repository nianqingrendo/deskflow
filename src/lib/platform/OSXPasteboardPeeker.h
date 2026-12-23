/*
 * 向 C++ 提供 macOS 剪贴板变化计数和拖放文件信息。
 * SPDX-FileCopyrightText: (C) 2013 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <stdint.h>

#import <CoreFoundation/CoreFoundation.h>

#if defined(__cplusplus)
extern "C"
{
#endif

  CFStringRef getDraggedFileURL();
  /// 无参数。读取通用剪贴板变化计数，不读取内容，系统不可用时返回零。
  int64_t getGeneralPasteboardChangeCount(void);

#if defined(__cplusplus)
}
#endif
