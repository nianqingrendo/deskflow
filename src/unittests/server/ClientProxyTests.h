/*
 * 声明客户端代理的按键和剪贴板协议测试。
 * SPDX-FileCopyrightText: (C) 2026 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "base/Log.h"

#include <QObject>

class ClientProxyTests : public QObject
{
  Q_OBJECT

private Q_SLOTS:
  void initTestCase();
  void macHintOnlyInProtocol18();
  void keyDown_data();
  void keyDown();
  void keyRepeat_data();
  void keyRepeat();
  void keyUp_data();
  void keyUp();
  /// 验证各版远程代理复用编码、抑制重复发送及重新请求。无参数和返回值，异常由测试框架处理。
  void clipboardSnapshotSentOnce();
  /// 验证无效快照被跳过，合法空剪贴板仍可同步。无参数和返回值，异常由测试框架处理。
  void emptyClipboardSnapshot();

private:
  Log m_log;
};
