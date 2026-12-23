/*
 * 验证剪贴板的内存读写和编码长度，并比较两种长度计算方法的耗时。
 * SPDX-FileCopyrightText: (C) 2025 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2011 Nick Bolton
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <cstddef>
#include <cstdint>
#include <string>

#include "ClipboardTests.h"
#include "deskflow/Clipboard.h"
#include "deskflow/ClipboardTypes.h"

namespace {

constexpr std::size_t kBitmapBytes = 8 * 1024 * 1024;
constexpr std::size_t kSingleFormatHeaderBytes = 3 * sizeof(uint32_t);

/// 在计时前给 clipboard 写入相同的 8 MiB 位图载荷。打开失败返回 false，分配或加锁失败时异常向上传递。
bool loadBenchmarkBitmap(Clipboard &clipboard)
{
  if (!clipboard.open(0)) {
    return false;
  }
  clipboard.add(IClipboard::Format::Bitmap, std::string(kBitmapBytes, '\0'));
  clipboard.close();
  return true;
}

} // namespace

void ClipboardTests::initTestCase()
{
  m_log.setFilter(LogLevel::Level::Verbose);
}

void ClipboardTests::basicFunction()
{
  Clipboard clipboard;

  std::string actual = clipboard.marshall();
  // seems to return "\0\0\0\0" but EXPECT_EQ can't assert this,
  // so instead, just assert that first char is '\0'.
  QCOMPARE((int)actual[0], 0);

  QVERIFY(clipboard.open(0));
  QVERIFY(clipboard.empty());
  QCOMPARE(clipboard.getTime(), 0);

  clipboard.close();

  QVERIFY(clipboard.open(1));
  QCOMPARE(clipboard.getTime(), 0);
}

void ClipboardTests::basicText()
{
  using enum IClipboard::Format;

  Clipboard clipboard;
  QVERIFY(clipboard.open(0));
  QVERIFY(!clipboard.has(Text));
  QCOMPARE(clipboard.get(Text), "");

  clipboard.add(Text, kTestString1);
  QVERIFY(clipboard.has(Text));
  QCOMPARE(clipboard.get(Text), kTestString1);

  std::string actual = clipboard.marshall();
  // string contains other data, but 8th char should be kText.
  QCOMPARE(static_cast<char>(Text), actual.at(7));
  QCOMPARE((int)actual[11], kTestString1.length());

  // // marshall closes the clipboard
  QVERIFY(clipboard.open(0));
  QVERIFY(clipboard.empty());

  clipboard.add(Text, kTestString2);
  QCOMPARE(clipboard.get(Text), kTestString2);
  clipboard.close();
}

void ClipboardTests::longerText()
{
  std::string text;
  text.append("Deskflow is Free and Open Source Software that lets you ");
  text.append("easily share your mouse and keyboard between multiple ");
  text.append("computers, where each computer has it's own display. No ");
  text.append("special hardware is required, all you need is a local area ");
  text.append("network. Deskflow is supported on Windows, Mac OS X and Linux.");

  Clipboard clipboard;
  clipboard.open(0);
  clipboard.add(IClipboard::Format::Text, text);
  clipboard.close();

  std::string actual = clipboard.marshall();

  // 4 asserts here, but that's ok because we're really just asserting 1
  // thing. the 32-bit size value is split into 4 chars. if the size is 287
  // (31 more than the 8-bit max size), the last char "rolls over" to 31
  // (this is caused by a bit-wise & on 0xff and 8-bit truncation). each
  // char before the last stores a bit-shifted version of the number, each
  // 1 more power than the last, which is done by bit-shifting [0] by 24,
  // [1] by 16, [2] by 8 ([3] is not bit-shifted).
  qInfo() << actual;
  QCOMPARE(actual[8], 0);   // 287 >> 24 = 287 / (256^3) = 0
  QCOMPARE(actual[9], 0);   // 287 >> 16 = 287 / (256^2) = 0
  QCOMPARE(actual[10], 1);  // 287 >> 8 = 287 / (256^1) = 1(.121)
  QCOMPARE(actual[11], 31); // 287 - 256 = 31
}

void ClipboardTests::htmlText()
{
  Clipboard clipboard;
  clipboard.open(0);
  clipboard.add(IClipboard::Format::HTML, kTestString1);
  clipboard.close();

  std::string actual = clipboard.marshall();

  // string contains other data, but 8th char should be kHTML.
  QCOMPARE(static_cast<int>(IClipboard::Format::HTML), static_cast<int>(actual.at(7)));
}

void ClipboardTests::dualText()
{
  Clipboard clipboard;
  clipboard.open(0);
  clipboard.add(IClipboard::Format::Text, kTestString1);
  clipboard.add(IClipboard::Format::HTML, kTestString2);
  clipboard.close();

  std::string actual = clipboard.marshall();

  // the number of formats is stored inside the first 4 chars.
  // the writeUInt32 function right-aligns numbers in 4 chars,
  // so if you right align 2, it will be "\0\0\0\2" in a string.
  // we assert that the char at the 4th index is 2 (the number of
  // formats that we've added).
  QCOMPARE((int)actual[3], 2);
}

void ClipboardTests::marshalText()
{
  Clipboard clipboard;
  clipboard.open(0);
  clipboard.add(IClipboard::Format::Text, kTestString1);
  clipboard.close();

  std::string actual = clipboard.marshall();
  // string contains other data, but should end in the string we added.
  QCOMPARE(actual.substr(12), kTestString1);
}

void ClipboardTests::unMarshalText()
{
  Clipboard clipboard;
  std::string data;
  data += (char)0;
  data += (char)0;
  data += (char)0;
  data += (char)0; // 0 formats added
  clipboard.unmarshall(data, 0);
  clipboard.open(0);

  QVERIFY(!clipboard.has(IClipboard::Format::Text));
  clipboard.close();
}

void ClipboardTests::unMarshalLongerText()
{
  Clipboard clipboard;

  std::string text;
  text.append("Deskflow is Free and Open Source Software that lets you ");
  text.append("easily share your mouse and keyboard between multiple ");
  text.append("computers, where each computer has it's own display. No ");
  text.append("special hardware is required, all you need is a local area ");
  text.append("network. Deskflow is supported on Windows, Mac OS X and Linux.");

  std::string data;
  data += (char)0;
  data += (char)0;
  data += (char)0;
  data += (char)1; // 1 format added
  data += (char)0;
  data += (char)0;
  data += (char)0;
  data += (char)IClipboard::Format::Text;
  data += (char)0;  // 287 >> 24 = 287 / (256^3) = 0
  data += (char)0;  // 287 >> 16 = 287 / (256^2) = 0
  data += (char)1;  // 287 >> 8 = 287 / (256^1) = 1(.121)
  data += (char)31; // 287 - 256 = 31
  data += text;

  clipboard.unmarshall(data, 0);
  clipboard.open(0);
  QCOMPARE(clipboard.get(IClipboard::Format::Text), text);
  clipboard.close();
}

void ClipboardTests::unMarshalTextAndHtml()
{
  Clipboard clipboard;
  std::string data;
  data += (char)0;
  data += (char)0;
  data += (char)0;
  data += (char)2; // 2 formats added
  data += (char)0;
  data += (char)0;
  data += (char)0;
  data += (char)IClipboard::Format::Text;
  data += (char)0;
  data += (char)0;
  data += (char)0;
  data += (char)14;
  data += kTestString1;
  data += (char)0;
  data += (char)0;
  data += (char)0;
  data += (char)IClipboard::Format::HTML;
  data += (char)0;
  data += (char)0;
  data += (char)0;
  data += (char)10;
  data += kTestString2;

  clipboard.unmarshall(data, 0);
  clipboard.open(0);
  QCOMPARE(clipboard.get(IClipboard::Format::Text), kTestString1);
  QCOMPARE(clipboard.get(IClipboard::Format::HTML), kTestString2);
  clipboard.close();
}

void ClipboardTests::equalClipboards()
{
  Clipboard clipboard1;
  clipboard1.open(0);
  clipboard1.add(IClipboard::Format::Text, kTestString1);
  clipboard1.close();

  Clipboard clipboard2;
  Clipboard::copy(&clipboard2, &clipboard1);

  clipboard2.open(0);
  QCOMPARE(clipboard2.get(IClipboard::Format::Text), kTestString1);
  clipboard2.close();
}

void ClipboardTests::marshalledSizeMatchesFormats()
{
  using enum IClipboard::Format;
  Clipboard clipboard;
  QCOMPARE(clipboard.marshalledSize(), sizeof(uint32_t));
  QCOMPARE(clipboard.marshalledSize(), clipboard.marshall().size());

  QVERIFY(clipboard.open(0));
  clipboard.add(Text, {});
  QCOMPARE(clipboard.marshalledSize(), kSingleFormatHeaderBytes);
  clipboard.add(Text, kTestString1);
  clipboard.add(HTML, kTestString2);
  clipboard.add(Bitmap, std::string(kTestString1.size(), '\0'));
  clipboard.close();
  const std::string encoded = clipboard.marshall();
  QCOMPARE(encoded, IClipboard::marshall(&clipboard));
  QCOMPARE(clipboard.marshalledSize(), encoded.size());

  Clipboard decoded;
  decoded.unmarshall(encoded, 0);
  QCOMPARE(decoded.marshalledSize(), encoded.size());
  QCOMPARE(decoded.marshall(), encoded);
}

void ClipboardTests::selectionRequiresSeparateChannelUnlessNegotiated()
{
  QVERIFY(shouldSyncClipboard(kClipboardClipboard, false));
  QVERIFY(shouldSyncClipboard(kClipboardSelection, false));
  QVERIFY(shouldSyncClipboard(kClipboardClipboard, true));
  QVERIFY(!shouldSyncClipboard(kClipboardSelection, true));
  QVERIFY(!shouldSyncClipboard(kClipboardEnd, false));
}

void ClipboardTests::reusesOnlyUnchangedNegotiatedClipboard()
{
  constexpr int64_t count = 42;
  constexpr std::size_t limit = 1024;
  QVERIFY(canReuseMacClipboard(true, count, count));
  QVERIFY(!canReuseMacClipboard(false, count, count));
  QVERIFY(!canReuseMacClipboard(true, count, count + 1));
  QVERIFY(!canReuseMacClipboard(true, 0, 0));
  QVERIFY(!canReuseMacClipboard(true, -1, -1));
  QVERIFY(!invalidateClipboardLimit(true, limit, limit));
  QVERIFY(invalidateClipboardLimit(true, limit, limit + 1));
  QVERIFY(invalidateClipboardLimit(true, limit, limit - 1));
  QVERIFY(invalidateClipboardLimit(false, limit, limit));
  QVERIFY(invalidateClipboardLimit(true, 0, 0));
}

void ClipboardTests::filtersEmptyFormatsAndKeepsTextWithinLimit()
{
  using enum IClipboard::Format;
  const auto limit = kSingleFormatHeaderBytes + kTestString1.size();
  Clipboard clipboard;
  QVERIFY(!clipboard.prepareForTransfer(limit));
  QVERIFY(clipboard.open(0));
  clipboard.add(Text, {});
  clipboard.close();
  QVERIFY(!clipboard.prepareForTransfer(limit));

  QVERIFY(clipboard.open(0));
  clipboard.add(Text, kTestString1);
  clipboard.add(HTML, {});
  clipboard.add(Bitmap, std::string(limit, 'x'));
  clipboard.close();
  QVERIFY(clipboard.prepareForTransfer(limit));
  QCOMPARE(clipboard.marshall().size(), limit);
  QVERIFY(clipboard.open(0));
  QCOMPARE(clipboard.get(Text), kTestString1);
  QVERIFY(!clipboard.has(HTML));
  QVERIFY(!clipboard.has(Bitmap));
  clipboard.close();
  QVERIFY(!clipboard.prepareForTransfer(limit - 1));
  QVERIFY(!clipboard.prepareForTransfer(0));
}

void ClipboardTests::rejectsInvalidSnapshotsWithoutChangingClipboard()
{
  using enum IClipboard::Format;
  constexpr IClipboard::Time originalTime = 42;
  Clipboard target;
  QVERIFY(target.open(originalTime));
  QVERIFY(target.empty());
  target.add(Text, kTestString1);
  target.close();
  const auto original = target.marshall();

  Clipboard source;
  const auto noFormats = source.marshall();
  QVERIFY(source.open(0));
  source.add(Text, {});
  source.close();
  const auto emptyText = source.marshall();
  QVERIFY(source.open(0));
  source.add(Text, kTestString2);
  source.add(HTML, kTestString2);
  source.close();
  const auto valid = source.marshall();
  auto duplicate = valid;
  constexpr auto formatLastByte = 2 * sizeof(uint32_t) - 1;
  duplicate[formatLastByte] = static_cast<char>(HTML);
  for (const auto &invalid : {std::string{}, noFormats, emptyText, valid.substr(0, sizeof(uint32_t) - 1),
                              valid.substr(0, valid.size() - 1), duplicate, valid + "x"}) {
    QVERIFY(!target.unmarshall(invalid, 0));
    QCOMPARE(target.marshall(), original);
    QCOMPARE(target.getTime(), originalTime);
  }
}

void ClipboardTests::ignoresUnknownFormatsAlongsideValidText()
{
  using enum IClipboard::Format;
  Clipboard source;
  QVERIFY(source.open(0));
  source.add(Text, kTestString1);
  source.add(HTML, kTestString2);
  source.close();
  auto data = source.marshall();
  constexpr auto formatLastByte = 2 * sizeof(uint32_t) - 1;
  data[kSingleFormatHeaderBytes + kTestString1.size() + sizeof(uint32_t) - 1] = static_cast<char>(TotalFormats);
  Clipboard target;
  QVERIFY(target.unmarshall(data, 0));
  QVERIFY(target.open(0));
  QCOMPARE(target.get(Text), kTestString1);
  QVERIFY(!target.has(HTML));
  target.close();
  data[formatLastByte] = static_cast<char>(TotalFormats);
  QVERIFY(!target.unmarshall(data, 0));
}

void ClipboardTests::marshalledSizePreservesClipboardState()
{
  constexpr std::size_t limit = 1024;
  constexpr IClipboard::Time timestamp = 42;
  Clipboard clipboard;
  QVERIFY(clipboard.open(timestamp));
  QVERIFY(clipboard.empty());
  std::string text(limit - kSingleFormatHeaderBytes, 'a');
  clipboard.add(IClipboard::Format::Text, text);
  QCOMPARE(clipboard.marshalledSize(), limit);
  QCOMPARE(clipboard.get(IClipboard::Format::Text), text);

  text.push_back('b');
  clipboard.add(IClipboard::Format::Text, text);
  clipboard.close();
  QCOMPARE(clipboard.marshalledSize(), limit + 1);
  QVERIFY(!clipboard.empty());
  QCOMPARE(clipboard.getTime(), timestamp);
  QCOMPARE(clipboard.marshalledSize(), limit + 1);
  QCOMPARE(clipboard.marshall().size(), limit + 1);

  QVERIFY(clipboard.open(0));
  QVERIFY(clipboard.empty());
  QCOMPARE(clipboard.marshalledSize(), sizeof(uint32_t));
  QVERIFY(!clipboard.has(IClipboard::Format::Text));
  clipboard.close();
}

void ClipboardTests::benchmarkClipboardSize()
{
  Clipboard clipboard;
  QVERIFY(loadBenchmarkBitmap(clipboard));
  std::size_t bytes = 0;
  QBENCHMARK {
    bytes = clipboard.marshalledSize();
  }
  QCOMPARE(bytes, kBitmapBytes + kSingleFormatHeaderBytes);
}

void ClipboardTests::benchmarkSerializedSize()
{
  Clipboard clipboard;
  QVERIFY(loadBenchmarkBitmap(clipboard));
  std::size_t bytes = 0;
  QBENCHMARK {
    bytes = clipboard.marshall().size();
  }
  QCOMPARE(bytes, kBitmapBytes + kSingleFormatHeaderBytes);
}

QTEST_MAIN(ClipboardTests)
