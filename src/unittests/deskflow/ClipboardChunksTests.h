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
  void sendOwnedChunks_data();
  void sendOwnedChunks();
  void backlogBeforeInput();
  void finishStartedTransferBeforeLatest();
  void discardPendingPreservesActiveAndOtherChannel();
  void discardIncomingUntilNextStart();
  void cancelOnDisconnect();
  void rejectInvalidSnapshot();
  void writeProtocolFormats();
  void assembleAllowsDataAtExpectedSizeAndLimit();
  void rejectMixedClipboardFrames();
  void assembleRejectsDataBeyondExpectedSize();
  void assembleRefusesExpectedSizeBeyondLimit();
  void assembleDiscardsOversizeTransferThenAcceptsNext();
  void assembleAcceptsStartDuringOversizeTransfer();

private:
  Log m_log;
};
