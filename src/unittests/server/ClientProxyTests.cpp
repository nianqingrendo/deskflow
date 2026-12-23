/*
 * 在内存流中验证客户端代理的按键和剪贴板消息字节。
 * SPDX-FileCopyrightText: (C) 2026 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "ClientProxyTests.h"

#include "../deskflow/MockEventQueue.h"
#include "deskflow/AppUtil.h"
#include "deskflow/Clipboard.h"
#include "deskflow/ProtocolUtil.h"
#include "io/IStream.h"
#include "server/ClientProxy1_0.h"
#include "server/ClientProxy1_1.h"
#include "server/ClientProxy1_6.h"
#include "server/ClientProxy1_7.h"
#include "server/ClientProxy1_8.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <QByteArray>
#include <QTest>

namespace {

class TestAppUtil : public AppUtil
{
public:
  int run() override
  {
    return 0;
  }

  std::vector<std::string> getKeyboardLayoutList() override
  {
    return {"en"};
  }

  std::string getCurrentLanguageCode() override
  {
    return "en";
  }
};

class CapturingStream : public deskflow::IStream
{
public:
  QByteArray take()
  {
    auto bytes = m_buffer;
    m_buffer.clear();
    return bytes;
  }

  void write(const void *buffer, uint32_t n) override
  {
    m_buffer.append(static_cast<const char *>(buffer), n);
  }

  void close() override
  {
  }

  uint32_t read(void *dst, uint32_t requested) override
  {
    const auto count = std::min(requested, static_cast<uint32_t>(input.size()));
    if (dst && count)
      std::memcpy(dst, input.constData(), count);
    input.remove(0, count);
    return count;
  }

  QByteArray input;

  void flush() override
  {
  }

  void shutdownInput() override
  {
  }

  void shutdownOutput() override
  {
  }

  void *getEventTarget() const override
  {
    return const_cast<CapturingStream *>(this);
  }

  bool isReady() const override
  {
    return false;
  }

  uint32_t getSize() const override
  {
    return 0;
  }

private:
  QByteArray m_buffer;
};

std::unique_ptr<ClientProxy> makeProxy(int minor, deskflow::IStream *stream, IEventQueue *events)
{
  // the 1.4 and later constructors assert the server pointer is non-null but only store it
  auto *server = reinterpret_cast<Server *>(0x1);

  std::unique_ptr<ClientProxy> proxy;
  switch (minor) {
  case 0:
    proxy = std::make_unique<ClientProxy1_0>("client", stream, events);
    break;
  case 1:
    proxy = std::make_unique<ClientProxy1_1>("client", stream, events);
    break;
  case 6:
    proxy = std::make_unique<ClientProxy1_6>("client", stream, server, events);
    break;
  case 7:
    proxy = std::make_unique<ClientProxy1_7>("client", stream, server, events);
    break;
  case 8:
    proxy = std::make_unique<ClientProxy1_8>("client", stream, server, events);
    break;
  default:
    break;
  }
  return proxy;
}

/// 每个测试代理使用独立队列，立即分派剪贴板发送事件，其他事件保留模拟队列的默认行为。
class ClipboardEventQueue final : public MockEventQueue
{
public:
  /// 记录 type 对应的发送处理器 handler。单代理不区分目标，无返回值，复制失败可能抛出 std::bad_alloc。
  void addHandler(EventTypes type, void *, const EventHandler &handler) override
  {
    if (type == EventTypes::StreamInputReady)
      inputReady = handler;
    if (type == EventTypes::ClipboardSending)
      m_send = handler;
  }

  EventHandler inputReady;

  /// 消费 event，并在调用后释放数据。无返回值，处理器异常向上传递。
  void addEvent(Event &&event) override
  {
    if (event.getType() == EventTypes::ClipboardSending) {
      const std::unique_ptr<EventData> owner(event.getDataObject());
      if (m_send)
        m_send(event);
    }
  }

private:
  EventHandler m_send;
};

struct ProxyUnderTest
{
  ClipboardEventQueue events;
  CapturingStream *stream = new CapturingStream;
  std::unique_ptr<ClientProxy> proxy;

  explicit ProxyUnderTest(int minor) : proxy(makeProxy(minor, stream, &events))
  {
    // drop the query-info and layout-sync messages the constructors send
    stream->take();
  }
};

const KeyID kKey = 0x61;
const KeyModifierMask kMask = 0;
const KeyButton kButton = 0x1e;
const int32_t kCount = 3;
const std::string kLang = "en";

} // namespace

void ClientProxyTests::initTestCase()
{
  // the 1.8 constructor reads the keyboard layouts through AppUtil::instance()
  static TestAppUtil appUtil;
}

/// 验证旧协议、缺省值和未知标识不会启用 Mac，正常握手仍确认。无参数、返回值，异常由 QtTest 处理。
void ClientProxyTests::macHintOnlyInProtocol18()
{
  for (const int minor : {6, 7, 8}) {
    for (const int hint : {0, 1, int(kInfoMacClient)}) {
      ProxyUnderTest test(minor);
      ProtocolUtil::writef(test.stream, kMsgDInfo, 0, 0, 800, 600, hint, 40, 50);
      test.stream->input = test.stream->take();
      QVERIFY(test.events.inputReady);
      test.events.inputReady(Event(EventTypes::StreamInputReady, test.stream));
      QCOMPARE(test.stream->take(), QByteArray("CIAK"));
      QCOMPARE(test.proxy->isMacClient(), minor == 8 && hint == kInfoMacClient);
      // 显示器变化补发的 DINF 不能改变已协商的提示。
      ProtocolUtil::writef(test.stream, kMsgDInfo, 0, 0, 640, 480, hint ? 0 : kInfoMacClient, 20, 20);
      test.stream->input = test.stream->take();
      test.events.inputReady(Event(EventTypes::StreamInputReady, test.stream));
      QCOMPARE(test.stream->take(), QByteArray("CIAK"));
      QCOMPARE(test.proxy->isMacClient(), minor == 8 && hint == kInfoMacClient);
    }
  }
}

// These formats are frozen because shipped third-party clients parse them byte
// for byte: Synergy 1.4 through 1.14.1 negotiate 1.4 through 1.7, Barrier and
// Input Leap negotiate 1.6, and Synergy 1.14.2 onwards and Deskflow negotiate 1.8.
void ClientProxyTests::keyDown_data()
{
  QTest::addColumn<int>("minor");
  QTest::addColumn<QByteArray>("expected");

  QTest::newRow("1.0") << 0 << "DKDN" + QByteArray::fromHex("0061 0000");
  QTest::newRow("1.1") << 1 << "DKDN" + QByteArray::fromHex("0061 0000 001e");
  QTest::newRow("1.6") << 6 << "DKDN" + QByteArray::fromHex("0061 0000 001e");
  QTest::newRow("1.7") << 7 << "DKDN" + QByteArray::fromHex("0061 0000 001e");
  QTest::newRow("1.8") << 8 << "DKDL" + QByteArray::fromHex("0061 0000 001e 00000002") + "en";
}

void ClientProxyTests::keyDown()
{
  QFETCH(int, minor);
  QFETCH(QByteArray, expected);

  ProxyUnderTest test(minor);
  test.proxy->keyDown(kKey, kMask, kButton, kLang);
  QCOMPARE(test.stream->take(), expected);
}

void ClientProxyTests::keyRepeat_data()
{
  QTest::addColumn<int>("minor");
  QTest::addColumn<QByteArray>("expected");

  QTest::newRow("1.0") << 0 << "DKRP" + QByteArray::fromHex("0061 0000 0003");
  QTest::newRow("1.1") << 1 << "DKRP" + QByteArray::fromHex("0061 0000 0003 001e");
  QTest::newRow("1.6") << 6 << "DKRP" + QByteArray::fromHex("0061 0000 0003 001e");
  QTest::newRow("1.7") << 7 << "DKRP" + QByteArray::fromHex("0061 0000 0003 001e");
  QTest::newRow("1.8") << 8 << "DKRP" + QByteArray::fromHex("0061 0000 0003 001e 00000002") + "en";
}

void ClientProxyTests::keyRepeat()
{
  QFETCH(int, minor);
  QFETCH(QByteArray, expected);

  ProxyUnderTest test(minor);
  test.proxy->keyRepeat(kKey, kMask, kCount, kButton, kLang);
  QCOMPARE(test.stream->take(), expected);
}

void ClientProxyTests::keyUp_data()
{
  QTest::addColumn<int>("minor");
  QTest::addColumn<QByteArray>("expected");

  QTest::newRow("1.0") << 0 << "DKUP" + QByteArray::fromHex("0061 0000");
  QTest::newRow("1.1") << 1 << "DKUP" + QByteArray::fromHex("0061 0000 001e");
  QTest::newRow("1.6") << 6 << "DKUP" + QByteArray::fromHex("0061 0000 001e");
  QTest::newRow("1.7") << 7 << "DKUP" + QByteArray::fromHex("0061 0000 001e");
  QTest::newRow("1.8") << 8 << "DKUP" + QByteArray::fromHex("0061 0000 001e");
}

void ClientProxyTests::keyUp()
{
  QFETCH(int, minor);
  QFETCH(QByteArray, expected);

  ProxyUnderTest test(minor);
  test.proxy->keyUp(kKey, kMask, kButton);
  QCOMPARE(test.stream->take(), expected);
}

void ClientProxyTests::clipboardSnapshotSentOnce()
{
  // 文本 A、零字节、B 对应的完整编码共 15 字节。实际传入的空对象不能被再次读取。
  const auto encoded = QByteArray::fromHex("00000001 00000000 00000003 410042");
  const auto expected = QByteArray("DCLP") + QByteArray::fromHex("00 00000000 01 00000002 3135") +
                        "DCLP" + QByteArray::fromHex("00 00000000 02 0000000f") + encoded +
                        "DCLP" + QByteArray::fromHex("00 00000000 03 00000000");
  Clipboard clipboard;
  const auto data = std::make_shared<const std::string>(encoded.toStdString());
  for (const int minor : {6, 7, 8}) {
    ProxyUnderTest test(minor);
    test.proxy->setClipboardSnapshot(kClipboardClipboard, &clipboard, data);
    QCOMPARE(test.stream->take(), expected);
    test.proxy->setClipboardSnapshot(kClipboardClipboard, &clipboard, data);
    QVERIFY(test.stream->take().isEmpty());
    test.proxy->setClipboardDirty(kClipboardClipboard, true);
    test.proxy->setClipboardSnapshot(kClipboardClipboard, &clipboard, data);
    QCOMPARE(test.stream->take(), expected);
  }
}

void ClientProxyTests::emptyClipboardSnapshot()
{
  constexpr int protocolMinor = 6;
  ProxyUnderTest test(protocolMinor);
  Clipboard clipboard;
  const auto data = std::make_shared<const std::string>(clipboard.marshall());
  test.proxy->setClipboardSnapshot(kClipboardEnd, &clipboard, data);
  test.proxy->setClipboardSnapshot(kClipboardSelection, &clipboard, {});
  QVERIFY(test.stream->take().isEmpty());

  const auto expected = QByteArray("DCLP") + QByteArray::fromHex("01 00000000 01 00000001 34") +
                        "DCLP" + QByteArray::fromHex("01 00000000 02 00000004 00000000") +
                        "DCLP" + QByteArray::fromHex("01 00000000 03 00000000");
  test.proxy->setClipboardSnapshot(kClipboardSelection, &clipboard, data);
  QCOMPARE(test.stream->take(), expected);
  test.proxy->setClipboardDirty(kClipboardSelection, true);
  test.proxy->setClipboard(kClipboardSelection, &clipboard);
  QCOMPARE(test.stream->take(), expected);
}

QTEST_MAIN(ClientProxyTests)
