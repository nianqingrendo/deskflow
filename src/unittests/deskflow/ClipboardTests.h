/*
 * 声明内存剪贴板的读写、序列化长度与性能测试。
 * SPDX-FileCopyrightText: (C) 2025 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <QTest>

#include "base/Log.h"

/// 各用例均无参数和返回值，使用 Qt 断言报告失败，内存分配或加锁异常由测试框架处理。
class ClipboardTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  // Test are run in order top to bottom
  void initTestCase();
  void basicFunction();
  void basicText();
  void longerText();
  void htmlText();
  void dualText();
  void marshalText();
  void unMarshalText();
  void unMarshalLongerText();
  void unMarshalTextAndHtml();
  void equalClipboards();
  /// 验证空剪贴板、零长度格式、多格式和替换内容的长度与编码相符。
  void marshalledSizeMatchesFormats();
  /// 验证临界长度、清空失败及后续复用，查询不能改变打开状态或时间戳。
  void marshalledSizePreservesClipboardState();
  /// 仅明确协商单剪贴板时省略选择区；旧端仍同步两个通道。
  void selectionRequiresSeparateChannelUnlessNegotiated();
  /// 仅单剪贴板协商成功、系统版本可靠且未变化时允许复用，容量上限变化必须重新筛选。
  void reusesOnlyUnchangedNegotiatedClipboard();
  /// 空快照和全为空的格式不可发送，混合格式中保留上限内的正文。
  void filtersEmptyFormatsAndKeepsTextWithinLimit();
  /// 长度不符、重复、截断或无可用内容时不得覆盖原快照。
  void rejectsInvalidSnapshotsWithoutChangingClipboard();
  /// 跨版本接收时跳过未知格式，并接受剩余的已知非空内容。
  void ignoresUnknownFormatsAlongsideValidText();
  /// 测量不生成传输副本的长度查询。
  void benchmarkClipboardSize();
  /// 测量旧路径生成完整传输副本后读取长度的耗时。
  void benchmarkSerializedSize();

private:
  const std::string kTestString1 = "deskflow rocks";
  const std::string kTestString2 = "String 020";
  Log m_log;
};
