/*
 * 声明剪贴板编码、发送及重组的 Qt 测试。
 * SPDX-FileCopyrightText: (C) 2025 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "base/Log.h"

#include <QTest>

class ClipboardChunksTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  // Test are run in order top to bottom
  void initTestCase();
  void backlogBeforeInput();
  void startFormatData();
  void formatDataChunk();
  void sendOwnedChunks_data();
  void sendOwnedChunks();
  void sendRejectsLengthBeyondView();
  void writeProtocolFormats();
  void endFormatData();
  void assembleAllowsDataAtExpectedSizeAndLimit();
  void assembleRejectsDataBeyondExpectedSize();
  void assembleRefusesExpectedSizeBeyondLimit();
  void assembleDiscardsOversizeTransferThenAcceptsNext();
  void assembleAcceptsStartDuringOversizeTransfer();

private:
  Log m_log;
};
