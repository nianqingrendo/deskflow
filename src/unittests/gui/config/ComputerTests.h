/*
 * Deskflow 设备模型与修饰键对话框的 Qt 测试入口。
 * SPDX-FileCopyrightText: (C) 2025 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <QTest>

class ComputerTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  // Test are run in order top to bottom
  void initTestCase();
  void basicFunctionality();
  void macClientCreationAndReload();
  void automaticModifiersSurviveUntilExplicitSelection();
  void manualChoicesSurviveNameChanges();
  void presetCanBeCancelledAndEdited();
  void serverCannotApplyPreset();

private:
  inline static const QString m_settingsPath = QStringLiteral("tmp/test");
  inline static const QString m_settingsFile = QStringLiteral("%1/Deskflow.conf").arg(m_settingsPath);
  inline static const QString m_stateFile = QStringLiteral("%1/Deskflow.state").arg(m_settingsPath);
};
