/*
 * 验证服务器事件和切屏后剪贴板读取的调度顺序。
 * SPDX-FileCopyrightText: (C) 2025 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2014 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "ServerTests.h"

#include "../deskflow/MockEventQueue.h"
#include "base/EventQueueTimer.h"
#include "server/ClipboardRead.h"
#include "server/Server.h"

namespace {
/// 模拟单个剪贴板通道的定时器，各覆盖函数遵守事件队列约定。
class ReadTimer final : public MockEventQueue
{
public:
  EventQueueTimer *newOneShotTimer(double duration, void *) override
  {
    delay = duration;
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
  /// 无参数或返回值，执行已登记的回调并传递异常。
  void tick()
  {
    const auto handler = next;
    QVERIFY(handler);
    handler(Event{});
  }
  EventHandler next;
  EventQueueTimer timer;
  double delay = 0;
};
} // namespace

/// 验证读取让出切屏调用栈、覆盖旧请求、占用重试和析构取消。无参数或返回值，分配失败抛出 std::bad_alloc。
void ServerTests::deferClipboardRead()
{
  ReadTimer queue;
  int obsolete = 0, attempts = 0;
  constexpr int availableAt = 3;
  {
    ClipboardRead reader;
    reader.start(queue, [&] { ++obsolete; return true; });
    const auto stale = queue.next;
    reader.start(queue, [&] { return ++attempts == availableAt; });
    stale(Event{});
    QCOMPARE(obsolete, 0);
    QCOMPARE(attempts, 0);
    double previous = 0;
    for (int i = 0; i < availableAt; ++i) {
      QVERIFY(queue.delay > previous);
      previous = queue.delay;
      queue.tick();
    }
    QCOMPARE(attempts, availableAt);
    QVERIFY(!queue.next);
    reader.start(queue, [] { return false; });
    for (size_t i = 0; i < ClipboardRead::delays.size(); ++i)
      queue.tick();
    QVERIFY(!queue.next);
    reader.start(queue, [] { return true; });
  }
  QVERIFY(!queue.next);
}

void ServerTests::SwitchToComputerInfo_alloc_computer()
{
  auto actual = new Server::SwitchToComputerInfo("test");
  QCOMPARE(actual->m_computer, "test");
  delete actual;
}

void ServerTests::KeyboardBroadcastInfo_alloc_stateAndComputers()
{
  auto info = new Server::KeyboardBroadcastInfo(Server::KeyboardBroadcastInfo::State::kOn, "test");
  QCOMPARE(info->m_state, Server::KeyboardBroadcastInfo::State::kOn);
  QCOMPARE(info->m_computers, "test");
  delete info;
}

QTEST_MAIN(ServerTests)
