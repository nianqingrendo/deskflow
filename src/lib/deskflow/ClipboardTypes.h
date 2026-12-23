/*
 * 剪贴板通道标识与协商后的通道选择规则。
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2002 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <cstddef>
#include <cstdint>

//! Clipboard ID
/*!
Type to hold a clipboard identifier.
*/
using ClipboardID = uint8_t;

//! @name Clipboard identifiers
//@{
// clipboard identifiers.  kClipboardClipboard is what is normally
// considered the clipboard (e.g. the cut/copy/paste menu items
// affect it).  kClipboardSelection is the selection on those
// platforms that can treat the selection as a clipboard (e.g. X
// windows).  clipboard identifiers must be sequential starting
// at zero.
static const ClipboardID kClipboardClipboard = 0;
static const ClipboardID kClipboardSelection = 1;

// the number of clipboards (i.e. one greater than the last clipboard id)
static const ClipboardID kClipboardEnd = 2;
//@}

/// 按通道 id 和协商状态决定是否同步。默认保留 X11 选择区，不抛出异常。
constexpr bool shouldSyncClipboard(ClipboardID id, bool singleClipboard) noexcept
{
  return id == kClipboardClipboard || (id == kClipboardSelection && !singleClipboard);
}

/// 已协商的 Mac 单剪贴板只有在缓存和当前系统计数均可靠且一致时才能复用，不抛出异常。
constexpr bool canReuseMacClipboard(bool singleClipboard, int64_t cached, int64_t current) noexcept
{
  return singleClipboard && cached > 0 && cached == current;
}

/// 根据共享开关及调整前后的容量上限判断是否需要丢弃旧快照，不抛出异常。
constexpr bool invalidateClipboardLimit(bool enabled, std::size_t previous, std::size_t current) noexcept
{
  return !enabled || current == 0 || previous != current;
}
