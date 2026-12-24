/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "GuiTestSettings.h"
#include "common/I18N.h"
#include "common/Settings.h"
#include "gui/MainWindow.h"
#include "gui/StyleUtils.h"
#include "gui/desktop/DesktopShell.h"
#include "gui/desktop/DeviceMap.h"
#include "gui/desktop/UpdatePage.h"
#include "gui/dialogs/ServerConfigDialog.h"
#include "gui/widgets/ComputerSetupView.h"
#include "gui/widgets/LogDock.h"

#include <QAction>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFontInfo>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>

using Mode = Settings::CoreMode;

class DesktopShellTests final : public QObject
{
  Q_OBJECT

public:
  static void initMain()
  {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
      qputenv("QT_QPA_PLATFORM", "offscreen");
  }

private Q_SLOTS:
  void initTestCase()
  {
    QVERIFY(GuiTestSettings::initialize(*this, m_workspace));
#ifdef Q_OS_WIN
    QApplication::setStyle("fusion");
    QVERIFY2(!QFontDatabase::families().isEmpty(), "Windows desktop tests require installed fonts");
    qInfo() << "Desktop renderer" << QApplication::platformName() << QFontInfo(QApplication::font()).family();
#endif
    const auto captures = qEnvironmentVariable("DESKFLOW_UI_CAPTURES");
    if (!captures.isEmpty())
      QVERIFY2(QDir().mkpath(captures), qPrintable(captures));
  }

  void init()
  {
    const auto name = QString::fromUtf8(QTest::currentTestFunction());
    Settings::setSettingsFile(m_workspace.filePath(name + ".conf"));
    Settings::setStateFile(m_workspace.filePath(name + ".state"));
    const bool hasChineseFont = QFontDatabase::writingSystems().contains(QFontDatabase::SimplifiedChinese);
    Settings::setValue(Settings::Core::Language, hasChineseFont ? "zh_CN" : "en");
    Settings::setValue(Settings::Core::ComputerName, "Windows-PC");
    Settings::setValue(Settings::Gui::Autohide, false);
    Settings::setValue(Settings::Gui::AutoStartCore, false);
#ifndef Q_OS_WIN
    Settings::setValue(Settings::Gui::LogExpanded, false);
#endif
    Settings::setValue(Settings::Gui::AutoUpdateCheck, false);
    Settings::setValue(Settings::Core::ProcessMode, Settings::ProcessMode::Desktop);
    Settings::setValue(Settings::Security::TlsEnabled, false);
    I18N::instance();
    QApplication::processEvents();
    deskflow::gui::updateIconTheme();
  }

  void firstUse()
  {
    Settings::setValue(Settings::Core::CoreMode, Mode::None);
    MainWindow window;
    window.resize(1024, 732);
    window.show();
    auto shell = window.findChild<DesktopShell *>();
    QVERIFY(shell);
    QCOMPARE(shell->page(), DesktopShell::Layout);
    capture(window, "setup");
    click(window, "rbModeClient");
    QCOMPARE(window.coreMode(), Mode::Client);
    auto host = window.findChild<QLineEdit *>("lineHostname");
    QVERIFY(host && host->isVisible());
    host->clear();
    QTest::keyClicks(host, "Workstation");
    QCOMPARE(Settings::value(Settings::Client::RemoteHost).toString(), QString("Workstation"));
    click(window, "nav-overview");
    QCOMPARE(shell->page(), DesktopShell::Overview);
    capture(window, "client");
    const auto key = Settings::Client::DynamicConnectionRetry;
    const bool wasRetry = Settings::value(key).toBool();
    click(window, "quick-" + key);
    QCOMPARE(Settings::value(key).toBool(), !wasRetry);
    shell->sync({Mode::Client, deskflow::core::ProcessState::Started,
                 deskflow::core::ConnectionState::Connected, {}, true, true});
    capture(window, "connected-example");
    shell->sync({Mode::Client, deskflow::core::ProcessState::Stopped,
                 deskflow::core::ConnectionState::Disconnected, {}, false, true});
    click(window, "quick-command");
    QCOMPARE(shell->page(), DesktopShell::Keyboard);
    verifySwitch(window, Settings::Client::InvertYScroll);
    capture(window, "keyboard");
    click(window, "nav-clipboard");
    QCOMPARE(shell->page(), DesktopShell::Clipboard);
    auto editor = window.findChild<QPlainTextEdit *>("outgoingText");
    QVERIFY(editor && editor->isVisible());
    QTest::keyClicks(editor, "Deskflow");
    QCOMPARE(editor->toPlainText(), QString("Deskflow"));
    capture(window, "clipboard");
    click(window, "nav-settings");
    verifySwitch(window, Settings::Gui::CloseToTray);
    capture(window, "settings");
    click(window, "nav-update");
    capture(window, "updates");
    auto check = window.findChild<QPushButton *>("checkForUpdates");
    QVERIFY(check && !check->isEnabled());
    click(window, "autoUpdate");
    QVERIFY(check->isEnabled());
    click(window, "autoUpdate");
    QVERIFY(!check->isEnabled());
    click(window, "nav-overview");
    click(window, "collapse");
    click(window, "collapse");
    verifyAppearanceAndLog(window);
  }

  void compactWindow()
  {
    Settings::setValue(Settings::Core::CoreMode, Mode::Client);
    Settings::setValue(Settings::Client::RemoteHost, QString(220, 'W'));
    MainWindow window;
    window.resize(window.minimumSize());
    window.show();
    const QStringList pages = {"overview", "screens", "keyboard", "clipboard", "settings", "update"};
    QStringList overflow;
    for (auto &name : pages) {
      click(window, "nav-" + name);
      auto scroll = window.findChild<QScrollArea *>("desktopScroll");
      QVERIFY(scroll);
      const bool hasFit = QTest::qWaitFor([scroll] { return scroll->horizontalScrollBar()->maximum() == 0; }, 1000);
      capture(window, "small-" + name);
      qInfo() << "Compact layout" << name << window.size() << scroll->viewport()->size()
              << scroll->widget()->minimumSizeHint() << scroll->horizontalScrollBar()->maximum()
              << scroll->verticalScrollBar()->maximum();
      if (!hasFit || scroll->horizontalScrollBar()->maximum() != 0)
        overflow.append(name);
      if (name == "keyboard" || name == "clipboard")
        QTRY_COMPARE_WITH_TIMEOUT(scroll->verticalScrollBar()->maximum(), 0, 1000);
      scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
      capture(window, "end-" + name);
    }
    QVERIFY2(overflow.isEmpty(), qPrintable(overflow.join(", ")));
  }

#ifdef Q_OS_WIN
  void windowsMenuAndBrand()
  {
    Settings::setValue(Settings::Gui::DesktopTheme, 2);
    Settings::setValue(Settings::Core::CoreMode, Mode::Server);
    Settings::setValue(Settings::Gui::LogExpanded, true);
    ServerConfig config;
    config.addClient("Mac-mini");
    config.commit();
    MainWindow window;
    const auto compact = window.minimumSize();
    window.show();
    // Windows clamps the initial geometry to the runner's 1024-pixel desktop before applying DPI scaling.
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const QSize desktop(1058, 730);
    window.setFixedSize(desktop);
    QTRY_COMPARE(window.size(), desktop);
    auto *shell = window.findChild<DesktopShell *>();
    QVERIFY(shell);
    shell->sync({Mode::Server, deskflow::core::ProcessState::Started,
                 deskflow::core::ConnectionState::Connected, {"Mac-mini"}, true, true});
    capture(window, "windows-brand");
    auto *name = window.findChild<QLabel *>("sidebarName");
    QVERIFY(name && name->isVisible());
    QCOMPARE(name->text(), QString("Deskflow"));
    qInfo() << "Brand" << window.devicePixelRatioF() << name->contentsRect().width()
            << name->fontMetrics().horizontalAdvance(name->text());
    QVERIFY(name->contentsRect().width() >= name->fontMetrics().horizontalAdvance(name->text()));
    QVERIFY(!window.findChild<QMenuBar *>());
    auto *tray = window.findChild<QSystemTrayIcon *>();
    QVERIFY(tray && !window.windowIcon().isNull());
    const auto expected = QIcon(":/desktop/icons/logo.svg").pixmap(32, 32).toImage();
    QVERIFY(!expected.isNull());
    QCOMPARE(QApplication::windowIcon().pixmap(32, 32).toImage(), expected);
    QCOMPARE(window.windowIcon().pixmap(32, 32).toImage(), expected);
    QCOMPARE(tray->icon().pixmap(32, 32).toImage(), expected);
    verifyMenu(window);
    click(window, "collapse");
    QVERIFY(!name->isVisible());
    click(window, "collapse");
    QVERIFY(name->isVisible());
    window.setFixedSize(compact);
    capture(window, "windows-compact");
    click(window, "applicationMenu");
    auto *menu = window.findChild<QMenu *>("desktopCommands");
    QVERIFY(menu && menu->isVisible());
    QTest::keyClick(menu, Qt::Key_Escape);
    QTRY_VERIFY(!menu->isVisible());
  }

  void logStartsCollapsedAfterUpgrade()
  {
    Settings::setValue(Settings::Gui::LogExpanded, true);
    {
      MainWindow window;
      window.show();
      auto *log = window.findChild<LogDock *>();
      QVERIFY(log && log->isHidden());
      log->toggleViewAction()->trigger();
      QTRY_VERIFY(log->isVisible());
      window.hide();
      window.show();
      QTRY_VERIFY(log->isVisible());
    }
    MainWindow reopened;
    reopened.show();
    auto *log = reopened.findChild<LogDock *>();
    QVERIFY(log && log->isHidden());
    QVERIFY(!log->toggleViewAction()->isChecked());
    capture(reopened, "log-on-reopen");
  }
#endif

  void addAndRemove()
  {
    Settings::setValue(Settings::Core::CoreMode, Mode::Server);
    ServerConfig config;
    ServerConfigDialog dialog(nullptr, config);
    dialog.show();
    auto view = dialog.findChild<ComputerSetupView *>();
    QVERIFY(view);
    auto grid = static_cast<QTableView *>(view)->model();
    const auto cell = grid->index(1, 1);
    QVERIFY(!cell.data().isValid());
    view->setCurrentIndex(cell);
    QTimer::singleShot(100, this, &DesktopShellTests::nameComputer);
    click(dialog, "btnNewComputer");
    QCOMPARE(cell.data().toString(), "Test-Mac");
    QVERIFY(!config.computerExists("Test-Mac"));
    click(dialog, "btnRemoveComputer");
    QVERIFY(!cell.data().isValid());
    dialog.reject();
  }

  void checkUpdateControl()
  {
    VersionChecker checker;
    UpdatePage page(checker);
    page.resize(760, 560);
    page.show();
    Settings::setValue(Settings::Gui::AutoUpdateCheck, false);
    page.refresh();
    checker.checkLatest();
    QCOMPARE(checker.phase(), VersionChecker::Phase::Idle);
    if (!qEnvironmentVariableIsSet("DESKFLOW_TEST_UPDATE_FEED"))
      return;

    click(page, "autoUpdate");
    QElapsedTimer timer;
    timer.start();
    click(page, "checkForUpdates");
    QTRY_VERIFY_WITH_TIMEOUT(checker.phase() != VersionChecker::Phase::Checking, 35000);
    qInfo() << "Update feed" << int(checker.phase()) << timer.elapsed() << "ms";
    capture(page, "feed");
    click(page, "autoUpdate");
    QCOMPARE(checker.phase(), VersionChecker::Phase::NoNewerVersion);
  }

  void multiDeviceLayout()
  {
    Settings::setValue(Settings::Core::CoreMode, Mode::Server);
    Settings::setValue(Settings::Core::ComputerName, "Workstation");
    ServerConfig config;
    for (const auto &device : {"Mac-mini", "Laptop", "Studio", "Linux-PC", "Long-computer-name-for-layout-tests"})
      config.addClient(device);
    config.commit();
    MainWindow window;
    window.resize(1024, 732);
    window.show();
    capture(window, "server");
    auto shell = window.findChild<DesktopShell *>();
    QVERIFY(shell);
    shell->sync({Mode::Server, deskflow::core::ProcessState::Started, deskflow::core::ConnectionState::Connected,
                 {"Mac-mini", "Linux-PC", "Laptop", "Studio"}, true, true});
    capture(window, "multi-example");
    shell->sync({Mode::Server, deskflow::core::ProcessState::Stopped,
                 deskflow::core::ConnectionState::Disconnected, {}, false, true});
    click(window, "nav-keyboard");
    auto targets = window.findChild<QComboBox *>("mappingTarget");
    QVERIFY(targets && targets->isVisible());
    QCOMPARE(targets->count(), 5);
    targets->setCurrentText("Mac-mini");
    QCOMPARE(targets->currentText(), QString("Mac-mini"));
#ifdef Q_OS_WIN
    const auto preset = Settings::macModifiers();
    QCOMPARE(targets->currentData().value<QList<int>>().mid(0, preset.size()), preset);
    QVERIFY(Settings::usesAutomaticModifiers("Mac-mini"));
#endif
    capture(window, "server-keys");
    click(window, "nav-clipboard");
    verifySwitch(window, Settings::Server::EnableClipboard);
    capture(window, "server-clipboard");
    click(window, "nav-screens");
    capture(window, "server-layout");
    auto original = window.serverConfig();
    QTimer::singleShot(100, this, [this] { moveComputer(false); });
    click(window, "btnConfigureServer");
    QVERIFY(window.serverConfig() == original);
    QTimer::singleShot(100, this, [this] { moveComputer(true); });
    click(window, "btnConfigureServer");
    QVERIFY(!(window.serverConfig() == original));
    QCOMPARE(ServerConfig(), window.serverConfig());
#ifdef Q_OS_WIN
    QVERIFY(Settings::usesAutomaticModifiers("Mac-mini"));
#endif
    click(window, "nav-overview");
    capture(window, "moved");
  }

private:
#ifdef Q_OS_WIN
  static void verifyMenu(MainWindow &window)
  {
    auto *menu = window.findChild<QMenu *>("desktopCommands");
    auto *log = window.findChild<LogDock *>();
    QVERIFY(menu && log && log->isHidden());
    click(window, "applicationMenu");
    QTRY_VERIFY(menu->isVisible());
    capture(*menu, "main-menu");
    QCOMPARE(menu->actions().size(), 4);
    for (auto *item : menu->actions()) {
      QVERIFY(item->menu() && !item->menu()->actions().isEmpty());
      for (auto *action : item->menu()->actions())
        QVERIFY(window.actions().contains(action));
    }
    auto *viewItem = menu->actions().at(2);
    auto *view = viewItem->menu();
    QCOMPARE(view->actions().first(), log->toggleViewAction());
    menu->setActiveAction(viewItem);
    QTest::keyClick(menu, Qt::Key_Right);
    QTRY_VERIFY(view->isVisible());
    capture(*view, "view-menu");
    QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, view->actionGeometry(log->toggleViewAction()).center());
    QTRY_VERIFY(log->isVisible());
    log->toggleViewAction()->trigger();
    QTRY_VERIFY(log->isHidden());
  }
#endif

  static void verifyAppearanceAndLog(MainWindow &window)
  {
    auto picker = window.findChild<QWidget *>("appearance");
    QVERIFY(picker);
    auto group = picker->findChild<QButtonGroup *>();
    QVERIFY(group);
    QTest::mouseClick(group->button(1), Qt::LeftButton);
    capture(window, "light");
    QTest::mouseClick(group->button(2), Qt::LeftButton);
    QCOMPARE(Settings::value(Settings::Gui::DesktopTheme).toInt(), 2);
    capture(window, "dark");
    QTest::mouseClick(group->button(1), Qt::LeftButton);
    click(window, "nav-screens");
    capture(window, "connection");
    auto log = window.findChild<LogDock *>();
    QVERIFY(log);
    log->toggleViewAction()->trigger();
    QTRY_VERIFY(log->isVisible());
    capture(window, "log");
    log->toggleViewAction()->trigger();
    QTRY_VERIFY(!log->isVisible());
  }

  static void nameComputer()
  {
    auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
    QVERIFY(dialog);
    QTimer::singleShot(2500, dialog, &QDialog::reject);
    auto name = dialog->findChild<QLineEdit *>("lineNameEdit");
    auto actions = dialog->findChild<QDialogButtonBox *>();
    QVERIFY(name && actions);
    name->clear();
    QTest::keyClicks(name, "Test-Mac");
    capture(*dialog, "new-device");
    QTest::mouseClick(actions->button(QDialogButtonBox::Save), Qt::LeftButton);
  }

  static void click(QWidget &window, const QString &name)
  {
    auto button = window.findChild<QAbstractButton *>(name);
    QVERIFY2(button && button->isVisible() && button->isEnabled(), qPrintable(name));
    QElapsedTimer timer;
    timer.start();
    auto position = button->rect().center();
    if (qobject_cast<QRadioButton *>(button))
      position.setX(button->style()->pixelMetric(QStyle::PM_ExclusiveIndicatorWidth) / 2);
    QTest::mouseClick(button, Qt::LeftButton, Qt::NoModifier, position);
    QApplication::processEvents();
    qInfo() << "click" << name << timer.elapsed() << "ms";
  }

  static void verifySwitch(QWidget &window, const QString &key)
  {
    const bool wasEnabled = Settings::value(key).toBool();
    click(window, key);
    QCOMPARE(Settings::value(key).toBool(), !wasEnabled);
    click(window, key);
    QCOMPARE(Settings::value(key).toBool(), wasEnabled);
  }

  static void capture(QWidget &widget, const QString &name)
  {
    QApplication::processEvents();
    auto path = qEnvironmentVariable("DESKFLOW_UI_CAPTURES");
    if (path.isEmpty())
      return;
    QTest::qWait(50);
    QVERIFY(widget.grab().save(QDir(path).filePath(name + ".png")));
  }

  static void moveComputer(bool shouldSave)
  {
    auto dialog = qobject_cast<ServerConfigDialog *>(QApplication::activeModalWidget());
    QVERIFY(dialog);
    QTimer::singleShot(2500, dialog, &QDialog::reject);
    auto view = dialog->findChild<ComputerSetupView *>();
    auto actions = dialog->findChild<QDialogButtonBox *>();
    QVERIFY(view && actions);
    capture(*dialog, "editor");
    const auto before = view->currentIndex();
    click(*dialog, "btnMoveRight");
    QVERIFY(view->currentIndex() != before);
    capture(*dialog, "editor-moved");
    auto button = actions->button(shouldSave ? QDialogButtonBox::Save : QDialogButtonBox::Cancel);
    QVERIFY(button && button->isEnabled());
    QTest::mouseClick(button, Qt::LeftButton);
  }

  QTemporaryDir m_workspace;
};

QTEST_MAIN(DesktopShellTests)
#include "DesktopShellTests.moc"
