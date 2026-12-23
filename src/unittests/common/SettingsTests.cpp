/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2025 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "SettingsTests.h"

#include <QFile>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>

void SettingsTests::initTestCase()
{
  QFile oldSettings(m_settingsFile);
  if (oldSettings.exists())
    oldSettings.remove();
}

void SettingsTests::setSettingsFile()
{
  Settings::setSettingsFile(m_settingsFile);
}

void SettingsTests::setStateFile()
{
  Settings::setStateFile(m_stateFile);
}

void SettingsTests::settingsFile()
{
  QVERIFY(Settings::settingsFile().endsWith(m_settingsFile));
}

void SettingsTests::settingsPath()
{
  QVERIFY(Settings::settingsPath().endsWith(m_settingsPath));
}

void SettingsTests::tlsDir()
{
  QVERIFY(Settings::tlsDir().endsWith(m_expectedTlsDir));
}

void SettingsTests::tlsTrustedServersDb()
{
  QVERIFY(Settings::tlsTrustedServersDb().endsWith(m_expectedTlsServerDB));
}

void SettingsTests::tlsTrustedClientsDb()
{
  QVERIFY(Settings::tlsTrustedClientsDb().endsWith(m_expectedTlsClientDB));
}

void SettingsTests::checkValidSettings()
{
  QSignalSpy spy(Settings::instance(), &Settings::settingsChanged);
  QVERIFY(spy.isValid());

  const auto keysToCheck = QRegularExpression(QLatin1String("[^%1]").arg(Settings::Core::ComputerName));
  const auto validKeys = Settings::validKeys().filter(keysToCheck);
  for (const auto &setting : validKeys) {
    const auto value = Settings::value(setting).toString();
    QCOMPARE(Settings::defaultValue(setting).toString(), value);

    Settings::setValue(setting, "NEW_VALUE");
    QCOMPARE(spy.count(), 1);
    QCOMPARE(qvariant_cast<QString>(spy.first().at(0)), setting);
    QCOMPARE(Settings::value(setting).toString(), "NEW_VALUE");

    Settings::setValue(setting);
    QCOMPARE(spy.count(), 2);
    QCOMPARE(Settings::value(setting).toString(), value);

    // Reset the spy for the next loop
    spy.clear();
    QCOMPARE(spy.count(), 0);
  }
}

void SettingsTests::checkCleanComputerName()
{
  const auto input = QStringLiteral("--!_ _-C@o#mpu$t%e^&*(r)= +Name\n[1]2|3?4--5>6<,7`~/8*90\\.lan--..    ..");
  const auto expected = QStringLiteral("Computer_Name_1234--567890.lan");

  Settings::setValue(Settings::Core::ComputerName, input);

  QCOMPARE(Settings::value(Settings::Core::ComputerName).toString(), expected);
}

void SettingsTests::checkCleanComputerName_LongName()
{
  QString input;
  input.fill('f', 300);
  input.prepend('.');

  QString expected;
  expected.fill('f', 255);

  Settings::setValue(Settings::Core::ComputerName, input);

  QCOMPARE(Settings::value(Settings::Core::ComputerName).toString(), expected);
}

void SettingsTests::checkClearState()
{
  Settings::setValue(Settings::Gui::WindowGeometry, QRect(1, 2, 3, 4));
  QVERIFY(Settings::value(Settings::Gui::WindowGeometry).toRect().isValid());

  Settings::clearState();

  QVERIFY(!Settings::value(Settings::Gui::WindowGeometry).toRect().isValid());
}

/** 验证首尾设备、空网格、短数组和新配置优先级。无参数、返回值或显式异常。 */
void SettingsTests::migrateLegacyGridPreservesNewMappings()
{
  QTemporaryDir dir;
  QVERIFY2(dir.isValid(), qPrintable(dir.errorString()));
  const auto path = dir.filePath("Deskflow.conf");
  const auto first = QStringLiteral("First");
  const auto last = QStringLiteral("Last");
  const auto ctrl = Settings::Computer::ModifierCtrl.arg(last);
  const auto altGr = Settings::Computer::ModifierAltGr.arg(last);
  QSettings legacy(path, QSettings::IniFormat);
  // 按 1.26 的磁盘格式构造三格网格，中间一格留空。
  constexpr int gridSize = 3;
  constexpr int legacySuper = 4;
  legacy.setValue("internalConfig/screens/size", gridSize);
  legacy.setValue("internalConfig/screens/1/name", first);
  legacy.setValue("internalConfig/screens/1/fixArray/size", 1);
  legacy.setValue("internalConfig/screens/1/fixArray/1/fix", true);
  legacy.setValue("internalConfig/screens/3/name", last);
  legacy.setValue("internalConfig/screens/3/switchCornerArray/size", 1);
  legacy.setValue("internalConfig/screens/3/switchCornerArray/1/switchCorner", true);
  legacy.setValue("internalConfig/screens/3/modifierArray/size", 2);
  legacy.setValue("internalConfig/screens/3/modifierArray/2/modifier", legacySuper);
  legacy.setValue("screen_Last/modifierCtrl", "shift");
  legacy.setValue(ctrl, "meta");
  legacy.setValue(altGr, "alt");
  legacy.sync();
  QCOMPARE(legacy.status(), QSettings::NoError);

  const auto restore = qScopeGuard([] { Settings::setSettingsFile(m_settingsFile); });
  Settings::setSettingsFile(path);
  QCOMPARE(Settings::value(Settings::Computer::Name.arg(first)).toString(), first);
  QCOMPARE(Settings::value(Settings::Computer::Name.arg(last)).toString(), last);
  QVERIFY(!Settings::knownComputers().contains(QString()));
  QVERIFY(Settings::value(Settings::Computer::HalfDuplexCapsLock.arg(first)).toBool());
  QVERIFY(!Settings::value(Settings::Computer::HalfDuplexNumLock.arg(first)).toBool());
  QVERIFY(Settings::value(Settings::Computer::SwitchCornerTopLeft.arg(last)).toBool());
  QVERIFY(!Settings::value(Settings::Computer::SwitchCornerTopRight.arg(last)).toBool());
  QCOMPARE(Settings::value(ctrl).toString(), "meta");
  QCOMPARE(Settings::value(altGr).toString(), "alt");
}

/** 提供旧修饰键数组及预期输出，包含禁用、缺失、非法和越界值。无参数、返回值或显式异常。 */
void SettingsTests::migrateLegacyModifiers_data()
{
  QTest::addColumn<QVariantList>("modifiers");
  QTest::addColumn<QString>("ctrl");
  QTest::addColumn<QString>("super");

  enum LegacyModifier { Default = -1, Shift, Ctrl, Alt, Meta, Super, None };
  QTest::newRow("swap-ctrl-super") << QVariantList{Shift, Super, Alt, Meta, Ctrl, None} << QStringLiteral("super")
                                  << QStringLiteral("ctrl");
  QTest::newRow("disabled-ctrl") << QVariantList{Default, None} << QStringLiteral("none") << QStringLiteral("super");
  QTest::newRow("missing-array") << QVariantList{} << QStringLiteral("ctrl") << QStringLiteral("super");
  QTest::newRow("invalid-ctrl") << QVariantList{Shift, "invalid"} << QStringLiteral("ctrl") << QStringLiteral("super");
  QTest::newRow("out-of-range") << QVariantList{Shift, None + 1} << QStringLiteral("ctrl") << QStringLiteral("super");
}

/** 在隔离文件中验证旧版目标值和缺省键位。参数由 QtTest 提供，无返回值或显式异常。 */
void SettingsTests::migrateLegacyModifiers()
{
  QFETCH(QVariantList, modifiers);
  QFETCH(QString, ctrl);
  QFETCH(QString, super);

  QTemporaryDir dir;
  QVERIFY2(dir.isValid(), qPrintable(dir.errorString()));
  const auto path = dir.filePath("Deskflow.conf");
  const auto name = QStringLiteral("Client");
  QSettings legacy(path, QSettings::IniFormat);
  legacy.beginWriteArray("internalConfig/screens");
  legacy.setArrayIndex(0);
  legacy.setValue("name", name);
  if (!modifiers.isEmpty()) {
    legacy.beginWriteArray("modifierArray");
    for (int i = 0; i < modifiers.size(); ++i) {
      legacy.setArrayIndex(i);
      legacy.setValue("modifier", modifiers.at(i));
    }
    legacy.endArray();
  }
  legacy.endArray();
  legacy.sync();
  QCOMPARE(legacy.status(), QSettings::NoError);

  const auto restore = qScopeGuard([] { Settings::setSettingsFile(m_settingsFile); });
  Settings::setSettingsFile(path);
  QCOMPARE(Settings::value(Settings::Computer::Name.arg(name)).toString(), name);
  QCOMPARE(Settings::value(Settings::Computer::ModifierCtrl.arg(name)).toString(), ctrl);
  QCOMPARE(Settings::value(Settings::Computer::ModifierSuper.arg(name)).toString(), super);
  QCOMPARE(Settings::value(Settings::Computer::ModifierAlt.arg(name)).toString(), "alt");
  QCOMPARE(Settings::value(Settings::Computer::ModifierAltGr.arg(name)).toString(), "altgr");
}

QTEST_MAIN(SettingsTests)
