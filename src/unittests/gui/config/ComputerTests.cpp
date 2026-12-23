/*
 * 验证设备键位在新增、改名、编辑、取消和再次加载期间的一致性。
 * SPDX-FileCopyrightText: (C) 2025 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2024 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>

#include "ComputerTests.h"
#include "common/Settings.h"
#include "gui/config/Computer.h"
#include "gui/dialogs/ComputerSettingsDialog.h"

namespace {
using enum KeyboardModifier;
constexpr int kCtrl = static_cast<int>(Ctrl);
constexpr int kSuper = static_cast<int>(Super);
constexpr int kDisabled = static_cast<int>(None);
} // namespace

void ComputerTests::initTestCase()
{
  QDir dir;
  QVERIFY(dir.mkpath(m_settingsPath));

  QFile oldSettings(m_settingsFile);
  if (oldSettings.exists())
    oldSettings.remove();

  Settings::setSettingsFile(m_settingsFile);
  Settings::setStateFile(m_stateFile);
}

void ComputerTests::basicFunctionality()
{
  Computer computer;
  QVERIFY(computer.isNull());

  computer.setName("stub");
  QVERIFY(!computer.isNull());

  computer.saveSettings(Settings::proxy());
  computer.loadSettings(Settings::proxy());
  QCOMPARE("stub", computer.name());
}

/// 检查构造、首次命名和已有映射重载。无参数、返回值或显式异常。
void ComputerTests::macClientCreationAndReload()
{
  const auto name = QStringLiteral("Mac-mini-Office");
  const Computer automatic(name);
  Computer manual;
  manual.setName(name);
  QVERIFY(automatic == manual);
#ifdef Q_OS_WIN
  QCOMPARE(automatic.modifier(kCtrl), kSuper);
  QCOMPARE(automatic.modifier(kSuper), kCtrl);
#else
  QCOMPARE(automatic.modifier(kCtrl), kCtrl);
#endif
  QCOMPARE(automatic.modifier(kDisabled), kDisabled);
  manual.saveSettings(Settings::proxy());
  Settings::setValue(Settings::Computer::ModifierCtrl.arg(name), QStringLiteral("none"));
  manual.loadSettings(Settings::proxy());
  QCOMPARE(manual.modifier(kCtrl), kDisabled);
  manual.setName(QStringLiteral("Mac-mini-Renamed"));
  QCOMPARE(manual.modifier(kCtrl), kDisabled);
}

/// 新设备未手选时保留自动标志，手选回原位也能阻止覆盖。无参数、返回值或显式异常。
void ComputerTests::automaticModifiersSurviveUntilExplicitSelection()
{
#ifdef Q_OS_WIN
  const QString name = QStringLiteral("Office-01");
  Computer computer(name);
  computer.saveSettings(Settings::proxy());
  computer.loadSettings(Settings::proxy());
  computer.saveSettings(Settings::proxy());
  QVERIFY(Settings::value(Settings::Computer::AutomaticModifiers.arg(name)).toBool());
  ComputerSettingsDialog dialog(nullptr, &computer);
  auto *ctrl = dialog.findChild<QComboBox *>("comboCtrl");
  QVERIFY(ctrl);
  ctrl->setCurrentIndex(kSuper);
  ctrl->setCurrentIndex(kCtrl);
  dialog.accept();
  QCOMPARE(dialog.result(), int(QDialog::Accepted));
  computer.saveSettings(Settings::proxy());
  QVERIFY(!Settings::usesAutomaticModifiers(name));
  QCOMPARE(Settings::value(Settings::Computer::ModifierCtrl.arg(name)).toString(), QStringLiteral("ctrl"));
#endif
}

/// 核对无效名称不提交，用户手填项优先于名称预览。无参数、返回值或显式异常。
void ComputerTests::manualChoicesSurviveNameChanges()
{
  Computer computer;
  ComputerSettingsDialog dialog(nullptr, &computer);
  auto *name = dialog.findChild<QLineEdit *>("lineNameEdit");
  auto *ctrl = dialog.findChild<QComboBox *>("comboCtrl");
  auto *super = dialog.findChild<QComboBox *>("comboSuper");
  QVERIFY(name && ctrl && super);
  name->setText("invalid name");
  dialog.accept();
  QVERIFY(computer.isNull());
  ctrl->setCurrentIndex(kDisabled);
  name->setText("MacBook-Pro");
#ifdef Q_OS_WIN
  QCOMPARE(super->currentIndex(), kCtrl);
  name->setText("Notebook");
  QCOMPARE(super->currentIndex(), kSuper);
  name->setText("MacBook-Pro");
#endif
  dialog.accept();
  QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
  QCOMPARE(computer.modifier(kCtrl), kDisabled);
  QCOMPARE(computer.modifier(kSuper), super->currentIndex());
}

/// 检查自定义名称手动应用预设，取消不写入，确认前允许再次编辑。无参数、返回值或显式异常。
void ComputerTests::presetCanBeCancelledAndEdited()
{
  Computer computer(QStringLiteral("Studio"));
  ComputerSettingsDialog dialog(nullptr, &computer);
  auto *apply = dialog.findChild<QPushButton *>("btnApplyMac");
  auto *ctrl = dialog.findChild<QComboBox *>("comboCtrl");
  QVERIFY(apply && ctrl);
#ifdef Q_OS_WIN
  QVERIFY(!apply->isHidden());
  apply->click();
  QCOMPARE(ctrl->currentIndex(), kSuper);
  dialog.reject();
  QCOMPARE(computer.modifier(kCtrl), kCtrl);
  apply->click();
  ctrl->setCurrentIndex(kDisabled);
  dialog.accept();
  QCOMPARE(computer.modifier(kCtrl), kDisabled);
  QCOMPARE(computer.modifier(kSuper), kCtrl);
  QCOMPARE(computer.modifier(static_cast<int>(AltGr)), static_cast<int>(Alt));
  computer.saveSettings(Settings::proxy());
  Computer restored;
  restored.loadSettings(Settings::proxy());
  QVERIFY(restored == computer);
#else
  QVERIFY(apply->isHidden());
#endif
}

/// 确认本机设置页隐藏 Mac 预设。无参数、返回值或显式异常。
void ComputerTests::serverCannotApplyPreset()
{
  Computer server(Settings::value(Settings::Core::ComputerName).toString());
  server.markAsServer();
  ComputerSettingsDialog dialog(nullptr, &server);
  auto *apply = dialog.findChild<QPushButton *>("btnApplyMac");
  QVERIFY(apply && apply->isHidden());
}

QTEST_MAIN(ComputerTests)
