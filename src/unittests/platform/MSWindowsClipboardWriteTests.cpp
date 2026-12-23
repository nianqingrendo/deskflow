/*
 * 以模拟 Windows 接口和手动定时器验证剪贴板写入重试，不打开或清空系统剪贴板。
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <optional>
#include <string>

#include <QScopeGuard>
#include <QTest>

#include "../deskflow/MockEventQueue.h"
#include "base/EventQueueTimer.h"
#include "base/Log.h"
#include "deskflow/Clipboard.h"
#include "platform/IMSWindowsClipboardFacade.h"
#include "platform/MSWindowsClipboard.h"
#include "platform/MSWindowsClipboardUTF16Converter.h"

namespace {

/// 手动推进唯一的剪贴板定时器。各覆盖函数遵循 IEventQueue 约定，复制回调可能抛出 std::bad_alloc。
class ManualTimers final : public MockEventQueue
{
public:
  EventQueueTimer *newOneShotTimer(double seconds, void *) override
  {
    delay = seconds;
    return &timer;
  }

  void addHandler(EventTypes, void *, const EventHandler &handler) override
  {
    next = handler;
  }

  void removeHandler(EventTypes, void *) override
  {
    next = {};
  }

  /// 触发当前事件的副本，无参数或返回值，回调异常传递给 Qt 测试。
  void tick()
  {
    const auto callback = next;
    QVERIFY(callback);
    callback(Event{});
  }

  double delay = 0;
  EventHandler next;
  EventQueueTimer timer;
};

/// 模拟本地占用、格式和序号。覆盖函数与接口参数及返回值一致，保存文本时可能抛出 std::bad_alloc。
class ClipboardFacade final : public IMSWindowsClipboardFacade
{
public:
  DWORD sequence() const override
  {
    return version;
  }

  bool open(HWND) override
  {
    ++attempts;
    if (changeOnOpen)
      ++version;
    return !busy;
  }

  void close() override
  {
    ++closes;
  }

  bool clear() override
  {
    ++clears;
    return true;
  }

  bool write(HANDLE handle, UINT format) override
  {
    if (format == CF_UNICODETEXT && !rejectText) {
      auto *text = static_cast<const wchar_t *>(GlobalLock(handle));
      if (text) {
        written = QString::fromWCharArray(text);
        GlobalUnlock(handle);
      }
    }
    GlobalFree(handle);
    return format != CF_UNICODETEXT || !rejectText;
  }

  bool available(UINT format) const override
  {
    return format == CF_DIB || format == CF_UNICODETEXT;
  }

  HANDLE read(UINT format) const override
  {
    return format == CF_DIB ? bitmap : textHandle;
  }

  DWORD version = 1;
  int attempts = 0;
  int closes = 0;
  int clears = 0;
  bool busy = false;
  bool changeOnOpen = false;
  bool rejectText = false;
  HGLOBAL bitmap = nullptr;
  HANDLE textHandle = nullptr;
  QString written;
};

/// 每个用例独占一套模拟接口，先析构写入器，最后释放事件队列。
struct Fixture
{
  ManualTimers events;
  ClipboardFacade facade;
  MSWindowsClipboard destination{nullptr, facade};

  /// 投递临时文本 text，可指定远端认领时的序号 grabSequence。返回是否写入或已安排重试，分配和加锁异常由测试处理。
  bool send(const std::string &text, std::optional<DWORD> grabSequence = std::nullopt)
  {
    Clipboard source;
    source.open(0);
    source.add(IClipboard::Format::Text, text);
    source.close();
    return destination.submit(source, events, grabSequence);
  }
};

} // namespace

/// 用例均无参数和返回值，失败由 Qt Test 断言报告，异常由测试框架处理。
class MSWindowsClipboardWriteTests final : public QObject
{
  Q_OBJECT
  Log m_log;

private Q_SLOTS:
  /// 本机已复制但尚未收到更改通知，迟到的远端正文不能抢占系统剪贴板。
  void localCopyBeforeFirstSubmitRejectsLateRemoteContent()
  {
    Fixture f;
    const DWORD grabbed = f.facade.version;
    ++f.facade.version;
    QVERIFY(!f.send("stale", grabbed));
    QVERIFY(!f.send("unknown", DWORD{0}));
    QCOMPARE(f.facade.attempts, 0);
    QCOMPARE(f.facade.clears, 0);
    QVERIFY(!f.events.next);
    QVERIFY(f.send("fresh", f.facade.version));
    QCOMPARE(f.facade.written, QStringLiteral("fresh"));
    QCOMPARE(f.facade.clears, 1);
  }

  /// 首次申请锁时恰好发生本机复制，取锁成功后仍须使用认领时的版本复核。
  void localCopyDuringFirstOpenRejectsRemoteContent()
  {
    Fixture f;
    f.facade.changeOnOpen = true;
    QVERIFY(!f.send("late", f.facade.version));
    QCOMPARE(f.facade.attempts, 1);
    QCOMPARE(f.facade.closes, 1);
    QCOMPARE(f.facade.clears, 0);
    QVERIFY(!f.events.next);
  }

  /// 另一通道的旧正文迟到时不能取消新版本已经安排的重试。
  void staleGrabPreservesNewerRetry()
  {
    Fixture f;
    const DWORD oldSequence = f.facade.version;
    ++f.facade.version;
    f.facade.busy = true;
    QVERIFY(f.send("new", f.facade.version));
    QVERIFY(!f.send("old", oldSequence));
    QCOMPARE(f.facade.attempts, 1);
    f.facade.busy = false;
    f.events.tick();
    QCOMPARE(f.facade.written, QStringLiteral("new"));
    QCOMPARE(f.facade.clears, 1);
  }

  /// 占用不阻塞，重试仅发送最后一份内容，已取消的回调不得干扰新请求。
  void busyThenLatestWins()
  {
    Fixture f;
    f.facade.busy = true;
    QVERIFY(f.send("old"));
    QCOMPARE(f.facade.attempts, 1);
    QCOMPARE(f.facade.clears, 0);
    QVERIFY(f.events.delay > 0);
    const auto stale = f.events.next;
    QVERIFY(stale);
    QVERIFY(f.send("latest"));
    f.facade.busy = false;
    stale(Event{});
    QCOMPARE(f.facade.clears, 0);
    f.events.tick();
    QCOMPARE(f.facade.written, QStringLiteral("latest"));
    QCOMPARE(f.facade.clears, 1);
    QCOMPARE(f.facade.closes, 1);
    QVERIFY(!f.events.next);
  }

  /// 获取锁的瞬间序号改变，也不得覆盖新复制的本机内容。
  void localChangeCancelsWrite()
  {
    Fixture f;
    f.facade.busy = true;
    QVERIFY(f.send("remote"));
    f.facade.busy = false;
    f.facade.changeOnOpen = true;
    f.events.tick();
    QCOMPARE(f.facade.clears, 0);
    QCOMPARE(f.facade.closes, 1);
    QVERIFY(!f.events.next);
  }

  /// 持续占用时限制重试次数，取消后不保留定时器。
  void boundedRetryAndCancellation()
  {
    Fixture f;
    f.facade.busy = true;
    QVERIFY(f.send("timeout"));
    constexpr int retryCount = 5;
    for (int i = 0; i < retryCount; ++i)
      f.events.tick();
    QCOMPARE(f.facade.attempts, retryCount + 1);
    QVERIFY(!f.events.next);
    QVERIFY(f.send("cancel"));
    f.destination.cancelWrite();
    QVERIFY(!f.events.next);
    QCOMPARE(f.facade.clears, 0);
  }

  /// 零格式、零字节格式或未知序号不能触发清空。
  void emptyAndUnknownLeaveClipboardUntouched()
  {
    Fixture f;
    Clipboard empty;
    QVERIFY(!f.destination.submit(empty, f.events));
    QVERIFY(!f.send(""));
    f.facade.version = 0;
    QVERIFY(!f.send("unknown"));
    QCOMPARE(f.facade.attempts, 0);
    QCOMPARE(f.facade.clears, 0);
    QVERIFY(!f.events.next);
  }

  /// 系统拒绝数据时报告失败，已经清空后不可盲目覆盖它。
  void reportsRejectedWrite()
  {
    Fixture f;
    f.facade.rejectText = true;
    QVERIFY(!f.send("failed"));
    QCOMPARE(f.facade.closes, 1);
    QVERIFY(!f.events.next);
  }

  /// 主机遇到占用只获取一次锁，后续由服务器异步重试。无参数、返回值或显式异常。
  void primaryReadBusyReturnsImmediately()
  {
    ClipboardFacade facade;
    facade.busy = true;
    constexpr uint64_t limit = 16;
    MSWindowsClipboard source(nullptr, limit);
    source.setFacade(facade);
    QVERIFY(!source.open(0));
    QCOMPARE(facade.attempts, 1);
    QCOMPARE(facade.clears, 0);
  }

  /// DIB 读取失败或超限仅过滤位图，文本格式仍可用。
  void bitmapFailureKeepsText()
  {
    ClipboardFacade facade;
    constexpr uint64_t limit = 16;
    const std::string expected = "keep this text";
    MSWindowsClipboardUTF16Converter converter;
    facade.textHandle = converter.fromIClipboard(expected);
    QVERIFY(facade.textHandle);
    const auto releaseText = qScopeGuard([&] { GlobalFree(facade.textHandle); });
    MSWindowsClipboard source(nullptr, limit);
    source.setFacade(facade);
    QVERIFY(source.open(0));
    QVERIFY(!source.has(IClipboard::Format::Bitmap));
    QCOMPARE(source.get(IClipboard::Format::Text), expected);
    source.close();
    facade.bitmap = GlobalAlloc(GMEM_MOVEABLE, limit + 1);
    QVERIFY(facade.bitmap);
    const auto cleanup = qScopeGuard([&] { GlobalFree(facade.bitmap); });
    Clipboard copy;
    QVERIFY(IClipboard::copy(&copy, &source));
    QVERIFY(copy.open(0));
    QVERIFY(!copy.has(IClipboard::Format::Bitmap));
    QCOMPARE(copy.get(IClipboard::Format::Text), expected);
    copy.close();
    QCOMPARE(facade.clears, 0);
  }
};

QTEST_MAIN(MSWindowsClipboardWriteTests)
#include "MSWindowsClipboardWriteTests.moc"
