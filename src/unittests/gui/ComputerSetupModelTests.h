/*
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QTemporaryDir>
#include <QTest>

class ComputerSetupModelTests : public QObject
{
  Q_OBJECT

public:
  static void initMain()
  {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
      qputenv("QT_QPA_PLATFORM", "offscreen");
  }

private Q_SLOTS:
  void initTestCase();
  void moveAndSwapPreserveComputers();
  void invalidMovesLeaveLayoutUntouched();
  void dropOnlyAddsToEmptyCells();
  void keyboardMovesAndProtectsServer();
  void largeGridScrollsToSelection();
  void resetAndSaveLayout();

private:
  QTemporaryDir m_settings;
};
