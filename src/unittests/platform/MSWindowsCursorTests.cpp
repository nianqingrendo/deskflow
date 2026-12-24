/*
 * 验证 Windows 主机回中前的隐藏与返回时的恢复，不移动真实指针或安装输入钩子。
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <QScopeGuard>
#include <QTest>

#include "platform/MSWindowsCursor.h"

/// 检查当前测试线程的光标状态。测试槽均无参数、返回值或异常。
class MSWindowsCursorTests final : public QObject
{
  Q_OBJECT

  /// 成对调整计数以读取初值。无参数，返回当前线程显示计数，无异常。
  static int displayCount() noexcept
  {
    ShowCursor(FALSE);
    return ShowCursor(TRUE);
  }

private Q_SLOTS:
  /// 在虚拟桌面外验证中心附近的像素都能被置顶遮挡窗接管，窗口不抢占前台。
  void parkingWindowCoversCenterAndRoundingOffsetsWithoutActivation()
  {
    constexpr int margin = 64;
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN) - margin;
    const int y = GetSystemMetrics(SM_YVIRTUALSCREEN) - margin;
    const HWND window = CreateWindowExW(
        WS_EX_TOOLWINDOW, L"STATIC", nullptr, WS_POPUP, x, y, 1, 1, nullptr, nullptr, GetModuleHandle(nullptr), nullptr
    );
    QVERIFY(window);
    const auto cleanup = qScopeGuard([&] { DestroyWindow(window); });
    QVERIFY(MSWindowsCursor::position(window, x, y));
    QVERIFY(IsWindowVisible(window));
    QVERIFY(GetForegroundWindow() != window);
    QVERIFY(GetWindowLongPtr(window, GWL_EXSTYLE) & WS_EX_TOPMOST);
    RECT bounds{};
    QVERIFY(GetWindowRect(window, &bounds));
    QVERIFY(PtInRect(&bounds, POINT{x - 1, y - 1}));
    QVERIFY(PtInRect(&bounds, POINT{x + 1, y + 1}));
    QVERIFY(MSWindowsCursor::release(window));
  }

  /// 没有前台窗口时，回中前必须清空箭头，重复切出或退出不可累积计数。
  void withoutForegroundClearsArrowBeforeWarpAndBalancesRepeatedReturns()
  {
    constexpr int cycles = 1000;
    const int initial = displayCount();
    const HCURSOR arrow = LoadCursor(nullptr, IDC_ARROW);
    QVERIFY(arrow);
    const HCURSOR saved = SetCursor(arrow);
    MSWindowsCursor cursor;
    const auto cleanup = qScopeGuard([&] {
      cursor.restore();
      SetCursor(saved);
    });
    cursor.restore();
    for (int i = 0; i < cycles; ++i) {
      QVERIFY(cursor.hide(nullptr, false));
      QVERIFY(!GetCursor());
      const int hidden = displayCount();
      QVERIFY(hidden < 0);
      SetCursor(arrow);
      QVERIFY(cursor.hide(nullptr, false));
      QVERIFY(!GetCursor());
      QCOMPARE(displayCount(), hidden);
      cursor.restore();
      cursor.restore();
      QCOMPARE(GetCursor(), arrow);
      QCOMPARE(displayCount(), initial);
    }
  }

  /// 进入时光标本来就隐藏，返回时保留原计数与其他代码新设的文本光标。
  void alreadyHiddenRestoresNegativeCountAndPreservesNewShape()
  {
    const HCURSOR text = LoadCursor(nullptr, IDC_IBEAM);
    QVERIFY(text);
    const HCURSOR saved = GetCursor();
    const int hidden = ShowCursor(FALSE);
    MSWindowsCursor cursor;
    const auto cleanup = qScopeGuard([&] {
      cursor.restore();
      ShowCursor(TRUE);
      SetCursor(saved);
    });
    QVERIFY(hidden < 0);
    QVERIFY(cursor.hide(nullptr, false));
    SetCursor(text);
    cursor.restore();
    QCOMPARE(GetCursor(), text);
    QCOMPARE(displayCount(), hidden);
  }

  /// 显示计数异常偏高时限制重试，仍清空形状，切回时回滚所有已做的调整。
  void excessiveDisplayCountBoundsRetriesAndRestoresOriginalCount()
  {
    constexpr int extra = 32;
    const HCURSOR saved = SetCursor(LoadCursor(nullptr, IDC_ARROW));
    const int initial = displayCount();
    for (int i = 0; i < extra; ++i) {
      ShowCursor(TRUE);
    }
    MSWindowsCursor cursor;
    const auto cleanup = qScopeGuard([&] {
      cursor.restore();
      for (int i = 0; i < extra; ++i) {
        ShowCursor(FALSE);
      }
      SetCursor(saved);
    });
    QVERIFY(!cursor.hide(nullptr, false));
    QVERIFY(!GetCursor());
    QVERIFY(displayCount() > initial);
    cursor.restore();
    QCOMPARE(displayCount(), initial + extra);
  }
};

QTEST_APPLESS_MAIN(MSWindowsCursorTests)
#include "MSWindowsCursorTests.moc"
