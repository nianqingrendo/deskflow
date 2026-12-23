/*
 * 验证服务端配置比较、外部键位兼容和解析失败时的回滚。
 * SPDX-FileCopyrightText: (C) 2025 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2014 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "ServerConfigTests.h"

#include <sstream>

#include <QScopeGuard>
#include <QTemporaryDir>

#include "common/KeyModifierID.h"
#include "common/Settings.h"
#include "server/Config.h"

class OnlySystemFilter : public InputFilter::Condition
{
public:
  Condition *clone() const override
  {
    return new OnlySystemFilter();
  }
  std::string format() const override
  {
    return "";
  }

  InputFilter::FilterStatus match(const Event &ev) override
  {
    return ev.getType() == EventTypes::System ? InputFilter::FilterStatus::Activate
                                              : InputFilter::FilterStatus::NoMatch;
  }
};

using namespace deskflow::server;

void ServerConfigTests::equalityCheck()
{
  Config a(nullptr);
  Config b(nullptr);
  QVERIFY(a.addComputer("computerA"));
  QVERIFY(a != b);

  QVERIFY(b.addComputer("computerB"));
  QVERIFY(a != b);

  QVERIFY(a.addComputer("computerB"));
  QVERIFY(a.addComputer("computerC"));
  QVERIFY(a.connect("computerA", Direction::Bottom, 0.0f, 0.5f, "computerB", 0.5f, 1.0f));
  QVERIFY(a.connect("computerB", Direction::Left, 0.0f, 0.5f, "computerB", 0.5f, 1.0f));
  QVERIFY(b.addComputer("computerA"));
  QVERIFY(b.addComputer("computerC"));
  QVERIFY(b.connect("computerA", Direction::Bottom, 0.0f, 0.5f, "computerB", 0.5f, 1.0f));
  QVERIFY(b.connect("computerB", Direction::Left, 0.0f, 0.5f, "computerB", 0.5f, 1.0f));
  QVERIFY(a.addOption("computerA", kOptionClipboardSharing, 1));
  QVERIFY(b.addOption("computerA", kOptionClipboardSharing, 1));
  QVERIFY(a.addOption(std::string(), kOptionClipboardSharing, 1));
  QVERIFY(b.addOption(std::string(), kOptionClipboardSharing, 1));

  a.getInputFilter()->addFilterRule(InputFilter::Rule{new OnlySystemFilter()});
  b.getInputFilter()->addFilterRule(InputFilter::Rule{new OnlySystemFilter()});
  QVERIFY(a.addAlias("computerA", "aliasA"));
  QVERIFY(b.addAlias("computerA", "aliasA"));
  /* TODO Fix linking to the proper libs
  NetworkAddress addr1("localhost", 8080);
  addr1.resolve();
  NetworkAddress addr2("localhost", 8080);
  addr2.resolve();
  a.setDeskflowAddress(addr1);
  b.setDeskflowAddress(addr2);
  */
  QVERIFY(a == b);
}

void ServerConfigTests::equalityCheck_diff_options()
{
  Config a(nullptr);
  Config b(nullptr);

  QVERIFY(a.addComputer("computerA"));
  QVERIFY(b.addComputer("computerA"));
  QVERIFY(a.addOption("computerA", kOptionClipboardSharing, 0));
  QVERIFY(b.addOption("computerA", kOptionClipboardSharing, 1));
  QVERIFY(a != b);
}

void ServerConfigTests::equalityCheck_diff_alias()
{
  Config a(nullptr);
  Config b(nullptr);

  QVERIFY(a.addComputer("computerA"));
  QVERIFY(b.addComputer("computerA"));
  QVERIFY(b.addAlias("computerA", "aliasA"));
  QVERIFY(a != b);

  QVERIFY(a.addAlias("computerA", "aliasA"));
  QVERIFY(b.addAlias("computerA", "aliasB"));
  QVERIFY(a != b);
}

void ServerConfigTests::equalityCheck_diff_filters()
{
  Config a(nullptr);
  Config b(nullptr);
  QVERIFY(a.addComputer("computerA"));
  QVERIFY(b.addComputer("computerA"));

  a.getInputFilter()->addFilterRule(InputFilter::Rule{new OnlySystemFilter()});
  QVERIFY(a != b);
}

// TODO FIX
/*
void ServerConfigTests::equalityCheck_diff_address()
{
  Config a(nullptr);
  Config b(nullptr);
  QVERIFY(a.addComputer("computerA"));
  QVERIFY(b.addComputer("computerA"));
  a.setDeskflowAddress(NetworkAddress(8000));
  b.setDeskflowAddress(NetworkAddress(9000));
  QVERIFY(a != b);
}
*/

void ServerConfigTests::equalityCheck_diff_neighbours1()
{
  Config a(nullptr);
  Config b(nullptr);
  QVERIFY(a.addComputer("computerA"));
  QVERIFY(a.addComputer("computerB"));
  QVERIFY(a.connect("computerA", Direction::Bottom, 0.0f, 0.5f, "computerB", 0.5f, 1.0f));
  QVERIFY(b.addComputer("computerA"));
  QVERIFY(b.addComputer("computerB"));
  QVERIFY(a != b);
  QVERIFY(b != a);
}

void ServerConfigTests::equalityCheck_diff_neighbours2()
{
  Config a(nullptr);
  Config b(nullptr);
  QVERIFY(a.addComputer("computerA"));
  QVERIFY(a.addComputer("computerB"));
  QVERIFY(a.connect("computerA", Direction::Bottom, 0.0f, 0.5f, "computerB", 0.5f, 1.0f));
  QVERIFY(b.addComputer("computerA"));
  QVERIFY(b.addComputer("computerB"));
  QVERIFY(b.connect("computerA", Direction::Bottom, 0.0f, 0.25f, "computerB", 0.25f, 1.0f));
  QVERIFY(a != b);
}

void ServerConfigTests::equalityCheck_diff_neighbours3()
{
  Config a(nullptr);
  Config b(nullptr);
  QVERIFY(a.addComputer("computerA"));
  QVERIFY(a.addComputer("computerB"));
  QVERIFY(a.addComputer("computerC"));
  QVERIFY(a.connect("computerA", Direction::Bottom, 0.0f, 0.5f, "computerB", 0.5f, 1.0f));
  QVERIFY(b.addComputer("computerA"));
  QVERIFY(b.addComputer("computerB"));
  QVERIFY(b.addComputer("computerC"));
  QVERIFY(b.connect("computerA", Direction::Bottom, 0.0f, 0.5f, "computerC", 0.5f, 1.0f));
  QVERIFY(a != b);
}

/** 提供外部配置开关的两种状态，无参数、返回值或显式异常。 */
void ServerConfigTests::legacyScreenModifiers_data()
{
  QTest::addColumn<bool>("external");
  QTest::newRow("external-enabled") << true;
  QTest::newRow("external-disabled") << false;
}

/** 按 QtTest 参数 external 验证旧映射的优先级和设备范围，无返回值，解析失败时测试报错。 */
void ServerConfigTests::legacyScreenModifiers()
{
  QFETCH(bool, external);
  QTemporaryDir dir;
  QVERIFY2(dir.isValid(), qPrintable(dir.errorString()));
  const auto previous = Settings::settingsFile();
  const auto restore = qScopeGuard([previous] { Settings::setSettingsFile(previous); });
  const auto path = dir.filePath("Deskflow.conf");
  const auto ctrlKey = Settings::Computer::ModifierCtrl.arg("Mac");
  QSettings settings(path, QSettings::IniFormat);
  settings.setValue(Settings::Server::ExternalConfig, external);
  settings.setValue(Settings::Core::ComputerName, "Host");
  settings.setValue(Settings::Computer::Name.arg("Host"), "Host");
  settings.setValue(Settings::Computer::Name.arg("Mac"), "Mac");
  settings.setValue(Settings::Computer::Name.arg("Other"), "Other");
  settings.setValue(Settings::Computer::Aliases.arg("Other"), QStringList{"Alias"});
  settings.setValue(ctrlKey, "meta");
  settings.setValue(Settings::Computer::ModifierSuper.arg("Mac"), "super");
  settings.setValue(Settings::Computer::ModifierAltGr.arg("Mac"), "altgr");
  settings.sync();
  QCOMPARE(settings.status(), QSettings::NoError);
  Settings::setSettingsFile(path);

  std::istringstream input(R"(section: screens
    ctrl = super
    HOST:
      ctrl = super
    Mac:
      ctrl = invalid
      ctrl = super
      CTRL = alt
      alt = super # 旧版映射
      super=alt
      altgr = alt
      shift = meta
      meta = none
    Other:
      ctrl = super = shift
      none = ctrl
      halfDuplexCapsLock = true
    Unknown:
      ctrl = super
    Alias:
      ctrl = super
    end
    section: links
      Host:
        right = Mac
    end)");
  Config config(nullptr);
  input >> config;
  QVERIFY(config.hasNeighbor("Host", Direction::Right));
  QVERIFY(!config.isComputer("Unknown"));
  const auto *mac = config.getOptions("Mac");
  QVERIFY(mac);
  QCOMPARE(mac->at(kOptionModifierMapForControl), OptionValue(external ? kKeyModifierIDSuper : kKeyModifierIDMeta));
  QCOMPARE(mac->at(kOptionModifierMapForAlt), OptionValue(external ? kKeyModifierIDSuper : kKeyModifierIDAlt));
  QCOMPARE(mac->at(kOptionModifierMapForSuper), OptionValue(external ? kKeyModifierIDAlt : kKeyModifierIDSuper));
  QCOMPARE(mac->at(kOptionModifierMapForAltGr), OptionValue(external ? kKeyModifierIDAlt : kKeyModifierIDAltGr));
  QCOMPARE(mac->at(kOptionModifierMapForShift), OptionValue(external ? kKeyModifierIDMeta : kKeyModifierIDShift));
  QCOMPARE(mac->at(kOptionModifierMapForMeta), OptionValue(external ? kKeyModifierIDNull : kKeyModifierIDMeta));
  for (const auto *name : {"Host", "Other"}) {
    const auto *options = config.getOptions(name);
    QVERIFY(options);
    QCOMPARE(options->at(kOptionModifierMapForControl), OptionValue(kKeyModifierIDControl));
    QVERIFY(!options->at(kOptionHalfDuplexCapsLock));
  }
  QCOMPARE(Settings::value(ctrlKey).toString(), "meta");
}

/// 仅新设备能按握手采用预设，旧配置、手动原位和外部选项优先。无参数及返回值，解析异常由 QtTest 处理。
void ServerConfigTests::detectedMacPreservesExistingMappings()
{
  QTemporaryDir dir;
  QVERIFY(dir.isValid());
  const auto previous = Settings::settingsFile();
  const auto restore = qScopeGuard([previous] { Settings::setSettingsFile(previous); });
  Settings::setSettingsFile(dir.filePath("Deskflow.conf"));
  Settings::setValue(Settings::Core::ComputerName, "Host");
  Settings::setValue(Settings::Server::ExternalConfig, true);
  for (const auto *name : {"Host", "Office", "Manual", "Legacy", "External"})
    Settings::setValue(Settings::Computer::Name.arg(name), name);
  Settings::setValue(Settings::Computer::ModifierCtrl.arg("Manual"), "none");
  Settings::setValue(Settings::Computer::ModifierCtrl.arg("Legacy"), "ctrl");
  Settings::setValue(Settings::Computer::AutomaticModifiers.arg("Office"), true);
  Settings::setValue(Settings::Computer::AutomaticModifiers.arg("Manual"), true);
  Settings::setValue(Settings::Computer::AutomaticModifiers.arg("External"), true);
  std::istringstream input("section: screens\nExternal:\nctrl = alt\nend\n");
  Config config(nullptr);
  input >> config;
  QCOMPARE(config.clientOptions("Office", true).at(kOptionModifierMapForControl), OptionValue(kKeyModifierIDSuper));
  QCOMPARE(config.clientOptions("Office", true).at(kOptionModifierMapForSuper), OptionValue(kKeyModifierIDControl));
  QCOMPARE(config.clientOptions("Office", false).at(kOptionModifierMapForControl), OptionValue(kKeyModifierIDControl));
  QCOMPARE(config.clientOptions("Manual", true).at(kOptionModifierMapForControl), OptionValue(kKeyModifierIDNull));
  QCOMPARE(config.clientOptions("Legacy", true).at(kOptionModifierMapForControl), OptionValue(kKeyModifierIDControl));
  QCOMPARE(config.clientOptions("External", true).at(kOptionModifierMapForControl), OptionValue(kKeyModifierIDAlt));
  QVERIFY(!config.isPair());
  Config pair(nullptr);
  QVERIFY(pair.addComputer("Host"));
  QVERIFY(pair.addComputer("Office"));
  QVERIFY(pair.addAlias("Office", "Alias"));
  QVERIFY(pair.isPair());
  QVERIFY(pair.addComputer("Third"));
  QVERIFY(!pair.isPair());
}

/** 验证残缺的 screens 段抛出读取异常且不会替换原配置，无参数或返回值。 */
void ServerConfigTests::unterminatedScreensPreserveLoadedConfig()
{
  Config config(nullptr);
  QVERIFY(config.addComputer("Original"));
  std::istringstream input("section: screens\nMac:\nalt = super\n");
  QVERIFY_THROWS_EXCEPTION(ServerConfigReadException, input >> config);
  QVERIFY(config.isComputer("Original"));
}

QTEST_MAIN(ServerConfigTests)
