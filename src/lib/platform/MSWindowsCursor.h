/*
 * 管理 Windows 主机离屏期间的指针形状、短暂捕获与显示计数。仅在所属桌面线程调用。
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <Windows.h>

/// 每个桌面独立保存一次切出的状态，无构造参数，无异常。
class MSWindowsCursor final
{
public:
  static constexpr UINT warpFinished = WM_APP + 1;

  /// 将低级钩子的透明窗口置于中心点 (x, y) 周围。返回定位结果，无异常。
  static bool position(HWND window, int x, int y) noexcept
  {
    constexpr int radius = 2;
    constexpr int size = radius * 2 + 1;
    return SetWindowPos(window, HWND_TOPMOST, x - radius, y - radius, size, size, SWP_NOACTIVATE | SWP_SHOWWINDOW);
  }

  /// 完成前台切换后隐藏指针。仅首次回中时允许前台窗口临时捕获。返回计数是否已隐藏，无异常。
  bool hide(HWND window, bool beforeWarp) noexcept
  {
    if (beforeWarp && window && GetForegroundWindow() == window && !GetCapture()) {
      SetCapture(window);
    }
    if (!m_hideCalls) {
      m_previous = GetCursor();
    }
    SetCursor(nullptr);
    constexpr int maxCalls = 10;
    while (m_hideCalls < maxCalls && !m_hidden) {
      ++m_hideCalls;
      m_hidden = ShowCursor(FALSE) < 0;
    }
    return m_hidden;
  }

  /// 释放指定窗口自己的捕获，保留其他窗口的捕获。返回释放结果，无异常。
  static bool release(HWND window) noexcept
  {
    return !window || GetCapture() != window || ReleaseCapture();
  }

  /// 窗口撤下后还原本次切出修改的显示次数和本线程原来的形状。无参数、返回值或异常。
  void restore() noexcept
  {
    if (m_hideCalls && !GetCursor() && m_previous) {
      SetCursor(m_previous);
    }
    while (m_hideCalls > 0) {
      ShowCursor(TRUE);
      --m_hideCalls;
    }
    m_hidden = false;
    m_previous = nullptr;
  }

private:
  HCURSOR m_previous = nullptr;
  int m_hideCalls = 0;
  bool m_hidden = false;
};
