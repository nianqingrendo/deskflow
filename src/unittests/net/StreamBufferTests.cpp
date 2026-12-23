/*
 * 通过 Qt Test 验证网络字节队列的顺序、边界、异常与相同工作负载下的耗时。
 * SPDX-FileCopyrightText: 2026 Deskflow contributors
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <array>
#include <cstring>
#include <limits>
#include <stdexcept>

#include <QTest>

#include "io/StreamBuffer.h"

/// 测试均无参数和返回值，预期异常由断言捕获，内存分配失败会中止测试。
class StreamBufferTests : public QObject
{
  Q_OBJECT

  static constexpr uint32_t kPage = 4096;
  static constexpr uint32_t kPacket = 12;
  static constexpr uint32_t kBatch = 10000;
  static constexpr uint32_t kClipboard = 256 * 1024;

private Q_SLOTS:
  /// 跨越原分块边界，交替读写并清空后重用。
  void preservesOrderAfterPartialReads()
  {
    StreamBuffer queue;
    const QByteArray first(kPage, 'A');
    const QByteArray next(kPage, 'B');
    constexpr uint32_t tail = 3;
    queue.write(first.constData(), kPage);
    queue.pop(kPage - tail);
    queue.write(next.constData(), kPage);
    const auto expected = first.right(tail) + next;
    QCOMPARE(queue.getSize(), kPage + tail);
    QCOMPARE(std::memcmp(queue.peek(queue.getSize()), expected.constData(), queue.getSize()), 0);
    queue.pop(queue.getSize() + 1);
    QVERIFY(queue.peek(0) == nullptr);
    queue.write(nullptr, 0);
    queue.write(next.constData(), kPage);
    queue.pop(0);
    QCOMPARE(std::memcmp(queue.peek(kPage), next.constData(), kPage), 0);
  }

  /// 非法长度、指针和读取范围不得改变已有内容。
  void rejectsInvalidAccessWithoutLosingData()
  {
    StreamBuffer queue;
    constexpr char byte = 'X';
    queue.write(&byte, sizeof(byte));
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, queue.write(nullptr, sizeof(byte)));
    QVERIFY_THROWS_EXCEPTION(std::out_of_range, queue.peek(sizeof(byte) + 1));
    QVERIFY_THROWS_EXCEPTION(std::length_error, queue.write(&byte, (std::numeric_limits<uint32_t>::max)()));
    QCOMPARE(queue.getSize(), sizeof(byte));
    QCOMPARE(*static_cast<const char *>(queue.peek(sizeof(byte))), byte);
  }

  /// 模拟持续积压时频繁短读，检查每个字节的先后顺序。
  void preservesSlidingWindow()
  {
    StreamBuffer queue;
    constexpr uint32_t window = 31;
    for (uint32_t i = 0; i < kBatch; ++i) {
      const auto value = static_cast<uint8_t>(i);
      queue.write(&value, sizeof(value));
      if (queue.getSize() > window) {
        QCOMPARE(*static_cast<const uint8_t *>(queue.peek(1)), static_cast<uint8_t>(i - window));
        queue.pop(1);
      }
    }
    QCOMPARE(queue.getSize(), window);
  }

  /// 反复交替大图与小包，队列不清空，检查回收大块空间时尾部数据仍保持顺序。
  void largeBurstsPreservePendingInput()
  {
    constexpr uint32_t rounds = 128;
    const QByteArray payload(kClipboard, 'P');
    StreamBuffer queue;
    constexpr char first = 'a';
    constexpr char second = 'b';
    for (uint32_t i = 0; i < rounds; ++i) {
      queue.write(payload.constData(), kClipboard);
      if (i != 0) {
        QCOMPARE(std::memcmp(queue.peek(2), "ab", 2), 0);
        queue.pop(2);
      }
      queue.write(&first, sizeof(first));
      QCOMPARE(std::memcmp(queue.peek(kClipboard), payload.constData(), kClipboard), 0);
      queue.pop(kClipboard);
      queue.write(&second, sizeof(second));
      QCOMPARE(queue.getSize(), 2U);
    }
    QCOMPARE(std::memcmp(queue.peek(2), "ab", 2), 0);
  }

  /// 每轮模拟一万次键鼠小包的写入、读取和消费。
  void benchmarkInputPackets()
  {
    const std::array<uint8_t, kPacket> packet{};
    StreamBuffer queue;
    QBENCHMARK {
      for (uint32_t i = 0; i < kBatch; ++i) {
        queue.write(packet.data(), kPacket);
        queue.peek(kPacket);
        queue.pop(kPacket);
      }
    }
    QCOMPARE(queue.getSize(), 0U);
  }

  /// 每轮模拟一份剪贴板内容分段到达后连续读取。
  void benchmarkClipboard()
  {
    const QByteArray data(kPage, 'C');
    StreamBuffer queue;
    QBENCHMARK {
      for (uint32_t i = 0; i < kClipboard; i += kPage)
        queue.write(data.constData(), kPage);
      queue.peek(kClipboard);
      queue.pop(kClipboard);
    }
    QCOMPARE(queue.getSize(), 0U);
  }
};

QTEST_APPLESS_MAIN(StreamBufferTests)
#include "StreamBufferTests.moc"
