/*
 * 在切屏事件结束后读取 Windows 主机剪贴板，同一通道只保留最近一次请求。
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <utility>

#include "base/IEventQueue.h"

/// 使用事件队列的单次定时器，不在输入线程上休眠或等待剪贴板解锁。
class ClipboardRead
{
public:
  // 首次读取让出当前事件，若被占用则逐次延长间隔。单位为秒。
  static constexpr std::array delays{0.004, 0.010, 0.020, 0.040, 0.080};

  ClipboardRead() = default;
  ClipboardRead(const ClipboardRead &) = delete;
  ClipboardRead &operator=(const ClipboardRead &) = delete;
  /// 无参数，取消尚未执行的任务，不抛异常。
  ~ClipboardRead()
  {
    cancel();
  }

  /// 在 events 上调度 read，返回 true 表示读取完成或无需再试。无返回值，分配失败可抛出 std::bad_alloc。
  void start(IEventQueue &events, std::function<bool()> read)
  {
    cancel();
    m_events = &events;
    schedule(std::move(read), 0);
  }

  /// 注销当前回调并使先前取出的回调失效。无参数或返回值，不抛异常。
  void cancel()
  {
    ++m_generation;
    if (m_timer) {
      m_events->removeHandler(EventTypes::Timer, m_timer);
      m_events->deleteTimer(m_timer);
      m_timer = nullptr;
    }
  }

private:
  /// 按 attempt 对应的时间安排 read。无返回值，分配失败抛出 std::bad_alloc，回调异常向上传递。
  void schedule(std::function<bool()> read, size_t attempt)
  {
    m_timer = m_events->newOneShotTimer(delays[attempt], nullptr);
    if (!m_timer)
      return;
    m_events->addHandler(EventTypes::Timer, m_timer, [this, read = std::move(read), attempt, generation = m_generation](const Event &) {
      if (generation != m_generation)
        return;
      cancel();
      const auto current = m_generation;
      if (!read() && current == m_generation && attempt + 1 < delays.size())
        schedule(read, attempt + 1);
    });
  }

  IEventQueue *m_events = nullptr;
  EventQueueTimer *m_timer = nullptr;
  uint64_t m_generation = 0;
};
