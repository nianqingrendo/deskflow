/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "MainWindow.h"
#include "ui_MainWindow.h"

#include "common/PlatformInfo.h"
#include "desktop/DesktopShell.h"
#include "desktop/DesktopUi.h"
#include "desktop/PreferencePages.h"
#include "widgets/LogDock.h"
#include "widgets/StatusBar.h"

#include <QAction>
#include <QMenu>
#include <QScreen>
#include <QShortcut>
#include <QTimer>

using DesktopUi::text;

void MainWindow::prepareConnectionForm()
{
  ui->horizontalLayout_2->setDirection(QBoxLayout::TopToBottom);
  ui->horizontalLayout_2->setSpacing(12);
  ui->horizontalLayout_2->setAlignment(ui->horizontalWidget, Qt::AlignRight);
  ui->horizontalLayout->setSpacing(10);
  ui->verticalLayout->setSpacing(14);
  ui->widget->setMaximumHeight(QWIDGETSIZE_MAX);
  ui->lblComputerName->setTextFormat(Qt::PlainText);
  ui->lblComputerName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  ui->horizontalLayout_5->setStretchFactor(ui->lblComputerName, 1);
  ui->lblIpAddresses->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  ui->horizontalLayout_5->setStretchFactor(ui->lblIpAddresses, 1);
  ui->rbModeServer->setText(text("Server · Share local input", "主控端 · 共享本机键鼠"));
  ui->rbModeClient->setText(text("Client · Use remote input", "接收端 · 使用其他电脑的键鼠"));
  ui->labelComputerName->setText(text("This computer", "本机名称"));
  ui->btnConfigureClient->setText(text("Client settings", "接收端设置"));
  ui->btnConfigureServer->setText(text("Edit layout", "调整布局"));
  ui->m_pLabelServerName->setText(text("Server", "主控地址"));
  ui->lineHostname->setPlaceholderText(text("Hostname or IP address", "主机名或 IP 地址"));
  for (auto button : {ui->btnConfigureClient, ui->btnConfigureServer, ui->btnToggleCore})
    button->setProperty("df", "button");
  for (auto button : {ui->btnEditName, ui->btnRestartCore, ui->btnSaveServerConfig})
    button->setProperty("df", "icon");
}

void MainWindow::createDesktopMenu()
{
  m_desktopMenu = new QMenu(this);
  m_desktopMenu->setObjectName("desktopCommands");
  for (auto *menu : {m_menuFile, m_menuEdit, m_menuView, m_menuHelp}) {
    m_desktopMenu->addMenu(menu);
    addActions(menu->actions());
  }
  const auto bind = [this](QKeySequence sequence, QMenu *menu) {
    auto *shortcut = new QShortcut(sequence, this);
    connect(shortcut, &QShortcut::activated, this, [this, menu] { m_desktop->openMenu(menu); });
  };
  bind(QKeySequence(Qt::Key_F10), m_desktopMenu);
  bind(QKeySequence(Qt::ALT | Qt::Key_F), m_menuFile);
  bind(QKeySequence(Qt::ALT | Qt::Key_E), m_menuEdit);
  bind(QKeySequence(Qt::ALT | Qt::Key_V), m_menuView);
  bind(QKeySequence(Qt::ALT | Qt::Key_H), m_menuHelp);
}

void MainWindow::setupDesktop()
{
  const auto page = m_desktop ? m_desktop->page() : DesktopShell::Overview;
  auto previous = takeCentralWidget();
  prepareConnectionForm();
  m_desktop = new DesktopShell(ui->topLevelWidget, m_serverConfig, m_versionChecker);
  setCentralWidget(m_desktop);
  if (previous != ui->topLevelWidget)
    previous->deleteLater();
  auto pages = m_desktop->preferences();
  connect(pages, &PreferencePages::settingsRequested, this, &MainWindow::openSettings);
  connect(pages, &PreferencePages::preferencesChanged, this, &MainWindow::syncDesktop);
  connect(pages, &PreferencePages::serverRequested, ui->btnConfigureServer, &QPushButton::click);
  connect(pages, &PreferencePages::clientRequested, ui->btnConfigureClient, &QPushButton::click);
  connect(pages, &PreferencePages::coreRestartRequested, this, [this] {
    if (m_coreProcess.isStarted())
      resetCore();
  });
  connect(m_desktop, &DesktopShell::trayRequested, this, [this](QPoint position) {
    m_trayIcon->contextMenu()->popup(position);
  });
  connect(m_desktop, &DesktopShell::menuRequested, this, [this] { m_desktop->openMenu(m_desktopMenu); });
  connect(m_desktop, &DesktopShell::layoutRequested, this, [this](const QString &name) {
    showConfigureServer({}, name);
  });
  connect(m_desktop, &DesktopShell::connectionRequested, this, [this] {
    if (coreMode() == CoreMode::Client)
      ui->lineHostname->setFocus();
    else
      ui->rbModeServer->setFocus();
  });
  connect(m_desktop, &DesktopShell::fingerprintRequested, this, &MainWindow::showMyFingerprint);
  connect(m_desktop, &DesktopShell::releasesRequested, this, &MainWindow::openGetNewVersionUrl);
  connect(m_desktop, &DesktopShell::statusRequested, this, &MainWindow::updateDesktopStatus);
  connect(m_desktop, &DesktopShell::powerRequested, this, [this] {
    if (m_coreProcess.processState() != ProcessState::Stopped)
      stopCore();
    else if (canRunCore())
      startCore();
    else
      m_desktop->selectPage(DesktopShell::Layout);
  });
  syncDesktop();
  m_desktop->selectPage(coreMode() == CoreMode::None ? DesktopShell::Layout : page);
}

void MainWindow::syncDesktop()
{
  if (!m_desktop)
    return;
  if (coreMode() != CoreMode::Server || m_coreProcess.processState() == ProcessState::Stopped)
    m_connectedClients.clear();
  m_desktop->sync({coreMode(), m_coreProcess.processState(), m_coreProcess.connectionState(),
                   m_connectedClients, m_secureSocket, canRunCore()});
  updateDesktopStatus();
}

void MainWindow::updateDesktopStatus()
{
  if (!m_desktop)
    return;
  const auto phase = m_versionChecker.phase();
  const bool hasUpdate = phase == VersionChecker::Phase::Ready || phase == VersionChecker::Phase::Available;
  const bool isConnecting = m_coreProcess.connectionState() == ConnectionState::Connecting;
  m_statusBar->setVisible(m_desktop->page() == DesktopShell::Layout || !m_logDock->isHidden() ||
                          hasUpdate || isConnecting || m_coreProcess.processState() == ProcessState::RetryPending);
}

void MainWindow::restoreWindow()
{
  const auto available = screen()->availableGeometry();
  const auto saved = Settings::value(Settings::Gui::WindowGeometry).toRect();
  const QSize preferred(1024, 732);
  const auto minimum = QSize(690, 510).boundedTo(available.size());
  setMinimumSize(minimum);
  if (saved.isValid() && saved.width() >= minimum.width() && saved.height() >= minimum.height() &&
      QGuiApplication::screenAt(saved.center())) {
    setGeometry(saved);
    return;
  }
  resize(preferred.boundedTo(available.size()));
  move(available.center() - rect().center());
}

void MainWindow::toggleLogVisible(bool isVisible)
{
  if (!this->isVisible() || isMinimized())
    return;
  if (!deskflow::platform::isWindows())
    Settings::setValue(Settings::Gui::LogExpanded, isVisible);
  updateDesktopStatus();
  Settings::setValue(Settings::Gui::WindowGeometry, geometry());
}
