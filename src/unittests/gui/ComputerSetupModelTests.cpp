/*
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "ComputerSetupModelTests.h"

#include "common/Settings.h"
#include "gui/ComputerSetupModel.h"
#include "gui/dialogs/ServerConfigDialog.h"
#include "gui/widgets/ComputerSetupView.h"

#include <QDialogButtonBox>
#include <QMimeData>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalSpy>
#include <QToolButton>
#include <memory>

void ComputerSetupModelTests::initTestCase()
{
#ifdef Q_OS_WIN
  QSKIP("Windows Settings does not honor XDG_CONFIG_HOME. Leave the user's configuration untouched.");
#endif
  QVERIFY(m_settings.isValid());
  QVERIFY(qputenv("XDG_CONFIG_HOME", m_settings.path().toUtf8()));
  QVERIFY(qputenv("XDG_STATE_HOME", m_settings.path().toUtf8()));
  QVERIFY(QDir(m_settings.path()).mkpath(kAppName));
  QVERIFY(Settings::settingsFile().startsWith(m_settings.path() + '/'));
  Settings::setSettingsFile(m_settings.filePath("Deskflow.conf"));
  Settings::setStateFile(m_settings.filePath("Deskflow.state"));
  Settings::setValue(Settings::Core::ComputerName, "host");
}

void ComputerSetupModelTests::moveAndSwapPreserveComputers()
{
  ComputerList computers(3);
  computers.resize(6);
  computers[0] = Computer("host");
  computers[0].markAsServer();
  computers[1] = Computer("Mac-mini-an-unusually-long-device-name-02");
  computers[2] = Computer("work-laptop");
  const auto original = computers;
  ComputerSetupModel model(computers, 3, 2);
  const auto host = model.index(0, 0);
  const auto client = model.index(0, 1);
  const auto empty = model.index(1, 1);
  QSignalSpy changes(&model, &ComputerSetupModel::computersChanged);

  QVERIFY(model.moveComputer(client, empty));
  QVERIFY(computers[1].isNull());
  QVERIFY(computers[4] == original[1]);
  QVERIFY(empty.data(Qt::ToolTipRole).toString().contains(original[1].name()));
  const std::unique_ptr<QMimeData> drag(model.mimeData({empty}));
  QVERIFY(static_cast<QAbstractItemModel &>(model).dropMimeData(drag.get(), Qt::MoveAction, -1, -1, host));
  QVERIFY(empty.data(ComputerSetupModel::IsServerRole).toBool());
  QVERIFY(computers[4] == original[0]);
  QVERIFY(computers[0] == original[1]);
  QVERIFY(computers[2] == original[2]);
  QCOMPARE(changes.count(), 2);
}

void ComputerSetupModelTests::invalidMovesLeaveLayoutUntouched()
{
  ComputerList computers(2);
  computers.resize(2);
  computers[0] = Computer("host");
  computers[0].markAsServer();
  const auto original = computers;
  ComputerSetupModel model(computers, 2, 1);
  ComputerSetupModel other(computers, 2, 1);
  const auto host = model.index(0, 0);
  const auto empty = model.index(0, 1);
  QSignalSpy changes(&model, &ComputerSetupModel::computersChanged);

  QVERIFY(empty.flags().testFlag(Qt::ItemIsSelectable));
  QVERIFY(!empty.flags().testFlag(Qt::ItemIsDragEnabled));
  QVERIFY(!model.moveComputer(empty, host));
  QVERIFY(!model.moveComputer(host, host));
  QVERIFY(!model.moveComputer(host, model.index(0, 2)));
  QVERIFY(!model.moveComputer(host, other.index(0, 1)));
  QVERIFY(!model.removeComputer(host));
  QVERIFY(!model.removeComputer(empty));
  QVERIFY(computers == original);
  QCOMPARE(changes.count(), 0);
}

void ComputerSetupModelTests::dropOnlyAddsToEmptyCells()
{
  ComputerList computers(2);
  computers.resize(2);
  computers[0] = Computer("host");
  computers[0].markAsServer();
  ComputerSetupModel model(computers, 2, 1);
  auto &table = static_cast<QAbstractItemModel &>(model);
  const auto cell = model.index(0, 1);
  QMimeData drag;
  drag.setData(ComputerSetupModel::mimeType(), "bad");
  QVERIFY(!table.dropMimeData(&drag, Qt::CopyAction, -1, -1, cell));
  QByteArray payload;
  QDataStream stream(&payload, QIODevice::WriteOnly);
  stream << -1 << -1 << Computer("mac");
  drag.setData(ComputerSetupModel::mimeType(), payload);
  QVERIFY(!table.dropMimeData(&drag, Qt::CopyAction, -1, -1, model.index(0, 0)));
  QVERIFY(table.dropMimeData(&drag, Qt::CopyAction, -1, -1, cell));
  QVERIFY(model.isFull());
  QCOMPARE(cell.data().toString(), QStringLiteral("mac"));
  QVERIFY(model.removeComputer(cell));
  QVERIFY(!model.isFull());
}

void ComputerSetupModelTests::keyboardMovesAndProtectsServer()
{
  ComputerList computers(4);
  computers.resize(8);
  computers[0] = Computer("host");
  computers[0].markAsServer();
  computers[1] = Computer("client");
  ComputerSetupModel model(computers, 4, 2);
  ComputerSetupView view(nullptr);
  view.setModel(&model);
  view.setCurrentIndex(model.index(0, 0));
  QVERIFY(!view.canMove(Qt::LeftArrow));
  QTest::keyClick(&view, Qt::Key_Right, Qt::ShiftModifier);
  QCOMPARE(view.currentIndex(), model.index(0, 1));
  QVERIFY(computers[1].isServer());
  QTest::keyClick(&view, Qt::Key_Delete);
  QVERIFY(computers[1].isServer());
  QTest::keyClick(&view, Qt::Key_Left);
  QTest::keyClick(&view, Qt::Key_Down, Qt::ShiftModifier | Qt::KeypadModifier);
  QCOMPARE(computers[4].name(), QStringLiteral("client"));
  QTest::keyClick(&view, Qt::Key_Backspace);
  QVERIFY(computers[4].isNull());
}

void ComputerSetupModelTests::largeGridScrollsToSelection()
{
  ComputerList computers(12);
  computers.resize(72);
  computers.last() = Computer("client");
  ComputerSetupModel model(computers, 12, 6);
  ComputerSetupView view(nullptr);
  view.setAttribute(Qt::WA_DontShowOnScreen);
  view.setModel(&model);
  view.resize(480, 320);
  view.show();
  QTRY_VERIFY(view.horizontalScrollBar()->maximum() > 0);
  QTRY_VERIFY(view.verticalScrollBar()->maximum() > 0);
  const auto last = model.index(5, 11);
  view.setCurrentIndex(last);
  QTRY_VERIFY(view.viewport()->rect().contains(view.visualRect(last)));
  QVERIFY(!view.canMove(Qt::RightArrow));
  QVERIFY(!view.canMove(Qt::DownArrow));
}

void ComputerSetupModelTests::resetAndSaveLayout()
{
  ServerConfig config;
  config.addClient("client");
  const auto original = config;
  ServerConfigDialog dialog(nullptr, config);
  auto *view = dialog.findChild<ComputerSetupView *>();
  auto *left = dialog.findChild<QToolButton *>("btnMoveLeft");
  auto *buttons = dialog.findChild<QDialogButtonBox *>();
  QVERIFY(view && left && buttons);
  const auto host = view->currentIndex();
  const auto client = host.siblingAtColumn(host.column() - 1);
  QCOMPARE(client.data().toString(), QStringLiteral("client"));
  left->click();
  QCOMPARE(view->currentIndex(), client);
  QVERIFY(config == original);
  buttons->button(QDialogButtonBox::Reset)->click();
  QCOMPARE(view->currentIndex(), host);
  QCOMPARE(client.data().toString(), QStringLiteral("client"));
  left->click();
  buttons->button(QDialogButtonBox::Save)->click();
  QCOMPARE(dialog.result(), int(QDialog::Accepted));
  const auto offset = client.row() * view->model()->columnCount() + client.column();
  QVERIFY(std::as_const(config).computers()[offset].isServer());

  const auto saved = config;
  ServerConfigDialog second(nullptr, config);
  QVERIFY(second.addClient("discard-me"));
  auto *actions = second.findChild<QDialogButtonBox *>();
  QVERIFY(actions);
  actions->button(QDialogButtonBox::Cancel)->click();
  QCOMPARE(second.result(), int(QDialog::Rejected));
  QVERIFY(config == saved);
}

QTEST_MAIN(ComputerSetupModelTests)
