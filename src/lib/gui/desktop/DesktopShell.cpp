/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DesktopShell.h"
#include "DesktopUi.h"
#include "DeviceMap.h"
#include "DeviceTopology.h"
#include "PreferencePages.h"
#include "UpdatePage.h"
#include "gui/TlsUtility.h"
#include "gui/config/ServerConfig.h"

#include <QAction>
#include <QButtonGroup>
#include <QLabel>
#include <QMenu>
#include <QCheckBox>
#include <QStackedWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

using DesktopUi::text;
using deskflow::core::ConnectionState;
using deskflow::core::ProcessState;
using CoreMode = Settings::CoreMode;

namespace {
QString status(const DesktopShell::State &state, bool isConnected)
{
  if (state.mode == CoreMode::None)
    return text("Setup required", "待配置");
  if (state.process == ProcessState::Stopping)
    return text("Stopping", "正在停止");
  if (state.process == ProcessState::Stopped)
    return text("Disconnected", "未连接");
  if (state.process == ProcessState::RetryPending)
    return text("Retrying", "重试中");
  if (state.process == ProcessState::Starting)
    return text("Starting", "启动中");
  if (state.mode == CoreMode::Server)
    return state.clients.isEmpty() ? text("Listening", "等待连接")
                                   : text("%1 connected", "已连接 %1 台").arg(state.clients.size());
  return isConnected ? text("Connected", "已连接") : text("Connecting", "连接中");
}

QLabel *label(const char *role)
{
  auto title = new QLabel;
  title->setTextFormat(Qt::PlainText);
  title->setProperty("df", role);
  return title;
}
} // namespace

DesktopShell::DesktopShell(QWidget *connectionForm, const ServerConfig &config, VersionChecker &checker)
    : m_config(config), m_theme(qBound(0, Settings::value(Settings::Gui::DesktopTheme).toInt(), 2)),
      m_connection(connectionForm)
{
  setObjectName("deskflowDesktop");
  setAttribute(Qt::WA_StyledBackground);
  auto root = new QHBoxLayout(this);
  root->setContentsMargins(0, 0, 0, 0);
  root->setSpacing(0);
  m_side = sidebar();
  root->addWidget(m_side);
  m_scroll = new QScrollArea;
  m_scroll->setObjectName("desktopScroll");
  m_scroll->setWidgetResizable(true);
  auto content = new QWidget;
  content->setObjectName("desktopContent");
  content->setAttribute(Qt::WA_StyledBackground);
  m_body = new QVBoxLayout(content);
  // Recompute the scroll area's size constraints when a page changes its visible controls.
  m_body->setSizeConstraint(QLayout::SetMinAndMaxSize);
  m_body->setContentsMargins(32, 26, 32, 26);
  m_body->setSpacing(20);
  m_body->addWidget(header());
  m_diagram = diagram();
  m_body->addWidget(m_diagram);
  m_preferences = new PreferencePages;
  m_preferences->setServerConfig(config);
  m_quick = shortcuts();
  m_body->addWidget(m_quick);
  m_advice = label("secondary");
  m_advice->setWordWrap(true);
  m_body->addWidget(m_advice);
  m_body->addWidget(m_connection);
  m_body->addWidget(m_preferences);
  m_updates = new UpdatePage(checker);
  m_body->addWidget(m_updates);
  m_body->addStretch();
  m_scroll->setWidget(content);
  content->setAutoFillBackground(false);
  root->addWidget(m_scroll, 1);
  connect(m_updates, &UpdatePage::releasesRequested, this, &DesktopShell::releasesRequested);
  connect(m_preferences, &PreferencePages::connectionRequested, this, [this] { selectPage(Layout); });
  connect(m_preferences, &PreferencePages::themeRequested, this, &DesktopShell::setTheme);
  auto timer = new QTimer(this);
  connect(timer, &QTimer::timeout, this, &DesktopShell::updateDuration);
  timer->start(1000);
  DesktopUi::applyTheme(m_theme);
  refreshStyle();
  selectPage(Overview);
}

QWidget *DesktopShell::header()
{
  auto bar = new QWidget;
  auto top = new QHBoxLayout(bar);
  top->setContentsMargins(0, 0, 0, 0);
  top->setSpacing(14);
  m_title = label("title");
  m_title->setObjectName("sectionTitle");
  m_status = label("status");
  m_status->setFixedHeight(25);
  m_status->setObjectName("connectionStatus");
  m_power = new QPushButton;
  m_power->setObjectName("overviewPower");
  m_power->setProperty("df", "button");
  top->addWidget(m_title);
  top->addWidget(m_status);
  top->addStretch();
  top->addWidget(m_power);
#ifdef Q_OS_WIN
  m_menuButton = new QPushButton;
  m_menuButton->setObjectName("applicationMenu");
  m_menuButton->setProperty("df", "icon");
  m_menuButton->setAccessibleName(text("Main menu", "主菜单"));
  m_menuButton->setToolTip(text("Main menu (F10)", "主菜单 (F10)"));
  m_menuButton->setIconSize(QSize(20, 20));
  m_menuButton->setFixedSize(36, 34);
  m_menuButton->setCursor(Qt::PointingHandCursor);
  top->addWidget(m_menuButton);
  connect(m_menuButton, &QPushButton::clicked, this, &DesktopShell::menuRequested);
#endif
  connect(m_power, &QPushButton::clicked, this, &DesktopShell::powerRequested);
  return bar;
}

void DesktopShell::openMenu(QMenu *menu)
{
  if (!m_menuButton || !menu)
    return;
  m_scroll->ensureWidgetVisible(m_menuButton, 0, 8);
  menu->setPalette(palette());
  for (auto *action : menu->actions()) {
    if (auto *child = action->menu())
      child->setPalette(palette());
  }
  const auto x = m_menuButton->width() - menu->sizeHint().width();
  menu->popup(m_menuButton->mapToGlobal(QPoint(x, m_menuButton->height() + 5)));
}

QWidget *DesktopShell::diagram()
{
  auto card = new QFrame;
  card->setProperty("df", "plate");
  auto stack = new QVBoxLayout(card);
  stack->setContentsMargins(0, 0, 0, 0);
  stack->setSpacing(0);
  m_map = new DeviceMap;
  stack->addWidget(m_map, 1);
  auto footer = new QHBoxLayout;
  footer->setContentsMargins(15, 4, 18, 4);
  m_tls = new QPushButton;
  m_tls->setObjectName("security");
  m_tls->setProperty("df", "link");
  m_elapsed = label("secondary");
  footer->addWidget(m_tls);
  footer->addStretch();
  footer->addWidget(m_elapsed);
  stack->addLayout(footer);
  connect(m_tls, &QPushButton::clicked, this, &DesktopShell::fingerprintRequested);
  connect(m_map, &DeviceMap::deviceActivated, this, &DesktopShell::showDevice);
  connect(m_map, &DeviceMap::editRequested, this, [this] {
    if (m_isServer)
      Q_EMIT layoutRequested({});
    else {
      selectPage(Layout);
      Q_EMIT connectionRequested();
    }
  });
  return card;
}

QWidget *DesktopShell::shortcuts()
{
  auto panel = new QWidget;
  auto layout = new QVBoxLayout(panel);
  layout->setSpacing(12);
  layout->setContentsMargins(0, 3, 0, 0);
  layout->addWidget(DesktopUi::heading(text("Quick settings", "快捷设置")));
  auto rows = DesktopUi::group(layout);
  auto link = [this](Page page, const QString &symbol, const QString &title) {
    auto next = new QPushButton(title + "  ›");
    next->setProperty("df", "link");
    next->setObjectName("quick-" + symbol);
    connect(next, &QPushButton::clicked, this, [this, page] { selectPage(page); });
    return next;
  };
  m_clipboardAction = new QStackedWidget;
  m_clipboardAction->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
  m_clipboardAction->addWidget(link(Clipboard, "clipboard", text("Test sharing", "同步测试")));
  auto holder = new QWidget;
  auto clipboard = new QHBoxLayout(holder);
  clipboard->setContentsMargins(0, 0, 0, 0);
  clipboard->addStretch();
  clipboard->addWidget(m_preferences->quickToggle(Settings::Server::EnableClipboard));
  m_clipboardAction->addWidget(holder);
  DesktopUi::row(rows, text("Shared clipboard", "共享剪贴板"),
                 text("Share text and images between computers", "在设备之间同步文字和图片"), m_clipboardAction, "clipboard");
  DesktopUi::row(rows, text("Key mapping", "快捷键映射"), text("Review modifier keys and mouse options", "查看修饰键映射与鼠标选项"),
                 link(Keyboard, "command", text("View keys", "查看映射")), "command");
  auto line = new QFrame;
  line->setProperty("df", "rule");
  line->setFixedHeight(1);
  rows->addWidget(line);
  auto retry = new QVBoxLayout;
  auto connection = new QVBoxLayout;
  rows->addLayout(retry);
  rows->addLayout(connection);
  m_clientRetry = DesktopUi::row(retry, text("Adaptive retry interval", "自动调整重连间隔"),
      text("Retry less often after repeated failures", "多次连接失败后，逐步延长重试间隔"),
      m_preferences->quickToggle(Settings::Client::DynamicConnectionRetry), "retry");
  m_connectionLink = DesktopUi::row(connection, text("Connection settings", "连接设置"),
      text("Change this computer’s role and layout", "设置本机角色和屏幕布局"),
      link(Layout, "retry", text("Configure", "配置")), "retry");
  return panel;
}

void DesktopShell::selectPage(Page page)
{
  m_page = page;
  auto nav = m_navigation->button(page);
  nav->setChecked(true);
  m_title->setText(nav->accessibleName());
  m_status->setVisible(page == Overview || page == Layout);
  m_power->setVisible(page == Overview);
  m_diagram->setVisible(page == Overview || page == Layout);
  m_quick->setVisible(page == Overview);
  m_advice->setVisible(page == Layout);
  m_connection->setVisible(page == Layout);
  m_preferences->setVisible(page >= Keyboard && page <= General);
  if (page >= Keyboard && page <= General) {
    m_preferences->selectPage(page - Keyboard);
    m_preferences->refresh(m_isServer);
  }
  m_updates->setVisible(page == Updates);
  if (page == Updates)
    m_updates->refresh();
  applyNavigation();
  m_scroll->verticalScrollBar()->setValue(0);
  Q_EMIT statusRequested(page == Layout);
}

void DesktopShell::sync(const State &state)
{
  m_isServer = state.mode == CoreMode::Server;
  m_clipboardAction->setCurrentIndex(m_isServer && !m_config.useExternalConfig() ? 1 : 0);
  m_clientRetry->setVisible(state.mode == CoreMode::Client);
  m_connectionLink->setVisible(state.mode != CoreMode::Client);
  const bool isActive = state.process != ProcessState::Stopped;
  const bool isSetup = state.mode == CoreMode::None || (!state.canRun && !isActive);
  const auto start = m_isServer ? text("Start", "启动共享") : text("Connect", "连接");
  const auto stop = m_isServer ? text("Stop", "停止共享") : text("Disconnect", "断开连接");
  m_power->setText(isSetup ? text("Set up", "设置连接") : isActive ? stop : start);
  m_power->setEnabled(state.process != ProcessState::Stopping);
  if (state.mode == CoreMode::None)
    m_advice->setText(text("Choose how to share your keyboard and mouse.", "请选择本机使用哪一台电脑的键鼠。"));
  else if (!m_isServer)
    m_advice->setText(text("Connection diagram only. Arrange all screens on the server.",
                           "这里只显示本机与主控的连接关系。请在主控电脑上调整所有屏幕的位置。"));
  else if (m_config.useExternalConfig())
    m_advice->setText(text("External layout. Only connected peers are shown.", "布局由外部配置管理，仅列出已连接的设备。"));
  else
    m_advice->setText(text("Edit the layout to add, move or configure computers.",
                           "点击「调整布局」添加、移动或配置电脑。相邻的屏幕可直接切换。"));
  updateConnection(state);
  m_preferences->refresh(m_isServer);
  m_updates->refresh();
}

void DesktopShell::updateConnection(const State &state)
{
  const bool isConnected = state.process == ProcessState::Started &&
      (m_isServer ? !state.clients.isEmpty() : state.connection == ConnectionState::Connected);
  m_map->setNodes(DeviceTopology::nodes(m_config, state.clients, isConnected), m_isServer);
  m_status->setText("●  " + status(state, isConnected));
  m_status->setProperty("online", isConnected);
  m_status->style()->unpolish(m_status);
  m_status->style()->polish(m_status);
  const bool hasTls = deskflow::gui::TlsUtility::isEnabled() || (isConnected && state.isSecure);
  auto security = hasTls ? text("TLS enabled", "已启用 TLS") : text("TLS disabled", "未启用 TLS");
  if (isConnected && state.isSecure)
    security = text("TLS encrypted", "TLS 加密");
  m_tls->setText(security);
  m_tls->setEnabled(hasTls);
  m_tls->setToolTip(hasTls ? text("Show my fingerprint", "查看本机指纹") : QString());
  m_tls->setIcon(DesktopUi::icon(hasTls ? "shield" : "circle", hasTls ? "#0aa980" : "#cf8024"));
  if (isConnected && !m_duration.isValid())
    m_duration.start();
  if (!isConnected)
    m_duration.invalidate();
  m_elapsed->setText(m_isServer ? text("Server", "主控端") : text("Connection diagram", "连接示意"));
  updateDuration();
}

void DesktopShell::updateDuration()
{
  if (!m_duration.isValid())
    return;
  const auto seconds = m_duration.elapsed() / 1000;
  const auto elapsed = QString("%1:%2:%3").arg(seconds / 3600, 2, 10, QChar('0'))
                           .arg(seconds / 60 % 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'));
  m_elapsed->setText((m_isServer ? text("Server", "主控端") : text("Connection diagram", "连接示意")) + "    " + elapsed);
}

void DesktopShell::showDevice(const QString &name)
{
  if (m_isServer) {
    Q_EMIT layoutRequested(name);
    return;
  }
  selectPage(Layout);
  Q_EMIT connectionRequested();
}

void DesktopShell::resizeEvent(QResizeEvent *event)
{
  QWidget::resizeEvent(event);
  const bool isNarrow = width() < 760;
  const int margin = isNarrow ? 12 : width() < 920 ? 20 : 32;
  m_body->setContentsMargins(margin, isNarrow ? 16 : 24, margin, isNarrow ? 16 : 22);
  m_body->setSpacing(isNarrow ? 16 : 20);
  applyNavigation();
}
