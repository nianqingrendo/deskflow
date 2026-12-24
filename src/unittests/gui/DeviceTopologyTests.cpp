/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "common/Settings.h"
#include "gui/config/ServerConfig.h"
#include "gui/desktop/DesktopUi.h"
#include "gui/desktop/DeviceTopology.h"

#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class DeviceTopologyTests final : public QObject
{
  Q_OBJECT
  using Node = DeviceMap::Node;

public:
  static void initMain()
  {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
      qputenv("QT_QPA_PLATFORM", "offscreen");
  }

private Q_SLOTS:
  void initTestCase()
  {
#ifdef Q_OS_WIN
    QSKIP("Windows Settings ignores XDG_CONFIG_HOME. Leave the live configuration untouched.");
#endif
    QVERIFY2(m_workspace.isValid(), qPrintable(m_workspace.errorString()));
    const auto base = m_workspace.path().toUtf8();
    QVERIFY(qputenv("XDG_CONFIG_HOME", base));
    QVERIFY(qputenv("XDG_STATE_HOME", base));
    QVERIFY(QDir(m_workspace.path()).mkpath(kAppName));
    QVERIFY(Settings::settingsFile().startsWith(m_workspace.path() + '/'));
  }

  void init()
  {
    const auto name = QString::fromUtf8(QTest::currentTestFunction());
    Settings::setSettingsFile(m_workspace.filePath(name + ".conf"));
    Settings::setStateFile(m_workspace.filePath(name + ".state"));
    Settings::setValue(Settings::Core::ComputerName, "desk");
  }

  void unsetModeIgnoresPreviousHosts()
  {
    Settings::setValue(Settings::Core::CoreMode, Settings::CoreMode::None);
    Settings::setValue(Settings::Client::RemoteHost, "previous");
    writeGrid({"old", "desk"});
    const auto nodes = DeviceTopology::nodes(ServerConfig(), {"old"}, false);
    QCOMPARE(nodes.size(), 1);
    QCOMPARE(nodes.first(), (Node{"desk", Node::kUnplaced, true, false, true}));
  }

  void clientUsesOnlyConfiguredAddressAndKeepsLocalOnline()
  {
    Settings::setValue(Settings::Core::CoreMode, Settings::CoreMode::Client);
    Settings::setValue(Settings::Client::RemoteHost, " ,  ,");
    const ServerConfig config;
    QCOMPARE(DeviceTopology::nodes(config, {}, false).size(), 1);
    Settings::setValue(Settings::Client::RemoteHost, " host.local, HOST.LOCAL, ");
    const auto nodes = DeviceTopology::nodes(config, {"unrelated"}, false);
    QCOMPARE(nodes.size(), 2);
    QCOMPARE(nodes.first(), (Node{"host.local", Node::kUnplaced, false, true, false}));
    QCOMPARE(nodes.last(), (Node{"desk", Node::kUnplaced, true, false, true}));
    QVERIFY(DeviceTopology::nodes(config, {}, true).first().isOnline);
  }

  void multipleAddressesRepresentOneHost()
  {
    Settings::setValue(Settings::Core::CoreMode, Settings::CoreMode::Client);
    Settings::setValue(Settings::Client::RemoteHost, "primary, fallback");
    const auto nodes = DeviceTopology::nodes(ServerConfig(), {}, true);
    QCOMPARE(nodes.size(), 2);
    const auto &host = nodes.first();
    QVERIFY(host.isOnline && host.isHost && !host.isLocal);
    QVERIFY(host.name.contains('2'));
    QVERIFY(!host.name.contains("primary") && !host.name.contains("fallback"));
  }

  void internalGridUsesRealSlotsAndAliases()
  {
    Settings::setValue(Settings::Core::CoreMode, Settings::CoreMode::Server);
    Settings::setValue(Settings::Server::GridWidth, 4);
    Settings::setValue(Settings::Computer::Aliases.arg("desk"), QStringList{"desk-alt"});
    Settings::setValue(Settings::Computer::Aliases.arg("remote"), QStringList{"screen-alt"});
    writeGrid({"left", "", "", "", "", "desk", "", "", "", "", "", "remote"});
    const ServerConfig config;
    const auto nodes = DeviceTopology::nodes(config, {"Desk-alt", "SCREEN-ALT", "remote", "guest", "GUEST"}, true);
    QCOMPARE(nodes.size(), 4);
    QCOMPARE(nodes.at(0), (Node{"left", {0, 0}, false, false, false}));
    QCOMPARE(nodes.at(1), (Node{"desk", {1, 1}, true, true, true}));
    QCOMPARE(nodes.at(2), (Node{"remote", {3, 2}, false, false, true}));
    QCOMPARE(nodes.at(3), (Node{"guest", Node::kUnplaced, false, false, true}));

    const auto offline = DeviceTopology::nodes(config, {"remote", "guest"}, false);
    QCOMPARE(offline.size(), 3);
    QVERIFY(!offline.last().isOnline);
    QVERIFY(offline.at(1).isOnline);
    QCOMPARE(config.numComputers(), 3);
  }

  void externalConfigIgnoresStoredInternalLayout()
  {
    Settings::setValue(Settings::Core::CoreMode, Settings::CoreMode::Server);
    Settings::setValue(Settings::Server::ExternalConfig, true);
    writeGrid({"stale", "", "desk"});
    const auto nodes = DeviceTopology::nodes(ServerConfig(), {"laptop", "tablet"}, true);
    QCOMPARE(nodes.size(), 3);
    QCOMPARE(nodes.first(), (Node{"desk", Node::kUnplaced, true, true, true}));
    QCOMPARE(nodes.at(1), (Node{"laptop", Node::kUnplaced, false, false, true}));
    QCOMPARE(nodes.last(), (Node{"tablet", Node::kUnplaced, false, false, true}));
  }

  void fullGridNeverLosesADeviceToAnUnplacedClient()
  {
    Settings::setValue(Settings::Core::CoreMode, Settings::CoreMode::Server);
    const auto screens = fullGrid();
    writeGrid(screens);
    const auto nodes = DeviceTopology::nodes(ServerConfig(), {"visitor"}, true);
    QCOMPARE(nodes.size(), screens.size() + 1);
    for (int i = 0; i < screens.size(); ++i) {
      QCOMPARE(nodes.at(i).name, screens.at(i));
      QCOMPARE(nodes.at(i).cell, QPoint(i % kServerGridWidth, i / kServerGridWidth));
    }
    QCOMPARE(nodes.last().cell, Node::kUnplaced);
  }

  void denseMap_data()
  {
    QTest::addColumn<int>("width");
    QTest::addColumn<int>("theme");
    QTest::newRow("compact-light") << 540 << 1;
    QTest::newRow("regular-dark") << 744 << 2;
  }

  void denseMap()
  {
    QFETCH(int, width);
    QFETCH(int, theme);
    Settings::setValue(Settings::Core::CoreMode, Settings::CoreMode::Server);
    const QString name = "workstation-" + QString(210, 'a') + "-office";
    auto screens = fullGrid();
    screens[1] = name;
    writeGrid(screens);

    DeviceMap map;
    map.setAttribute(Qt::WA_DontShowOnScreen);
    DesktopUi::applyStyle(&map, theme);
    const auto nodes = DeviceTopology::nodes(ServerConfig(), {name, "visitor"}, true);
    map.setNodes(nodes, true);
    map.resize(width, width == 540 ? map.minimumSizeHint().height() : map.sizeHint().height());
    map.show();
    QCoreApplication::processEvents();
    QVERIFY(!map.grab().isNull());

    const auto buttons = map.findChildren<QAbstractButton *>(Qt::FindDirectChildrenOnly);
    QCOMPARE(buttons.size(), nodes.size() + 1);
    QAbstractButton *longName = nullptr;
    QAbstractButton *visitor = nullptr;
    QList<QRect> occupied;
    for (auto *button : buttons) {
      QVERIFY(button->isVisible() && button->geometry().isValid());
      QVERIFY(map.rect().contains(button->geometry()));
      for (const auto &area : std::as_const(occupied))
        QVERIFY2(!button->geometry().intersects(area), qPrintable(button->accessibleName()));
      occupied.append(button->geometry());
      if (button->accessibleName().startsWith(name))
        longName = button;
      if (button->accessibleName().startsWith("visitor"))
        visitor = button;
    }
    QVERIFY(longName && visitor);
    QVERIFY(longName->toolTip().contains(name));
    QVERIFY(longName->width() < longName->fontMetrics().horizontalAdvance(name));
    QVERIFY(visitor->y() > longName->y());
    QCOMPARE(longName->focusPolicy(), Qt::StrongFocus);

    QSignalSpy selected(&map, &DeviceMap::deviceActivated);
    QTest::keyClick(longName, Qt::Key_Return);
    QTest::keyClick(visitor, Qt::Key_Space);
    QCOMPARE(selected.size(), 2);
    QCOMPARE(selected.at(0).first().toString(), name);
    QCOMPARE(selected.at(1).first().toString(), QStringLiteral("visitor"));
    QSignalSpy edit(&map, &DeviceMap::editRequested);
    auto *action = map.findChild<QPushButton *>();
    QVERIFY(action);
    QTest::mouseClick(action, Qt::LeftButton);
    QCOMPARE(edit.size(), 1);
  }

private:
  static QStringList fullGrid()
  {
    QStringList screens{"desk"};
    for (int i = 1; i < kServerGridWidth * kServerGridHeight; ++i)
      screens.append(QStringLiteral("device-%1").arg(i));
    return screens;
  }

  static void writeGrid(const QStringList &names)
  {
    auto &settings = Settings::proxy();
    settings.beginGroup("internalConfig");
    settings.beginWriteArray("screens");
    for (int i = 0; i < names.size(); ++i) {
      settings.setArrayIndex(i);
      settings.setValue("name", names.at(i));
    }
    settings.endArray();
    settings.endGroup();
    settings.sync();
  }

  QTemporaryDir m_workspace;
};

QTEST_MAIN(DeviceTopologyTests)
#include "DeviceTopologyTests.moc"
