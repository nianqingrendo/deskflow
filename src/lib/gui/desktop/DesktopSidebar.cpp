/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DesktopShell.h"
#include "DesktopUi.h"
#include "PreferencePages.h"

#include <QButtonGroup>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

using DesktopUi::text;

namespace {
struct Section
{
  const char *symbol;
  const char *english;
  const char *chinese;
};
constexpr Section sections[] = {
    {"overview", "Overview", "设备概览"}, {"screens", "Screen layout", "屏幕布局"},
    {"keyboard", "Mouse & keyboard", "键鼠设置"}, {"clipboard", "Clipboard", "剪贴板"},
    {"settings", "General", "通用设置"}, {"update", "Updates", "软件更新"}
};

QPushButton *navigationItem(const QString &title, const QString &symbol)
{
  auto button = new QPushButton;
  button->setObjectName("nav-" + symbol);
  button->setAccessibleName(title);
  button->setToolTip(title);
  button->setProperty("df", "nav");
  button->setProperty("symbol", symbol);
  button->setFixedHeight(41);
  button->setIconSize(QSize(19, 19));
  button->setCursor(Qt::PointingHandCursor);
  return button;
}
} // namespace

QWidget *DesktopShell::sidebar()
{
  auto side = new QFrame;
  side->setProperty("df", "side");
  auto rail = new QVBoxLayout(side);
  rail->setContentsMargins(14, 18, 14, 18);
  rail->setSpacing(5);
  m_brand = new QWidget;
  auto brand = new QHBoxLayout(m_brand);
  brand->setContentsMargins(6, 0, 0, 0);
  brand->setSpacing(10);
  auto logo = new QLabel;
  logo->setPixmap(QIcon(":/desktop/icons/logo.svg").pixmap(37, 37));
  auto name = new QLabel("Deskflow");
  name->setObjectName("sidebarName");
  name->setContentsMargins(0, 0, 4, 0);
  name->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Preferred);
  name->setProperty("df", "brand");
  brand->addWidget(logo);
  brand->addWidget(name);
  auto top = new QHBoxLayout;
  top->setSpacing(0);
  top->addWidget(m_brand);
  top->addStretch();
  m_collapse = new QPushButton;
  m_collapse->setProperty("df", "icon");
  m_collapse->setFixedSize(32, 34);
  m_collapse->setIconSize(QSize(18, 18));
  m_collapse->setObjectName("collapse");
  top->addWidget(m_collapse);
  rail->addLayout(top);
  rail->addSpacing(20);
  m_navigation = new QButtonGroup(this);
  for (int i = 0; const auto &item : sections) {
    if (i == General) {
      auto rule = new QFrame;
      rule->setProperty("df", "rule");
      rule->setFixedHeight(1);
      rail->addSpacing(8);
      rail->addWidget(rule);
      rail->addSpacing(8);
    }
    auto button = navigationItem(text(item.english, item.chinese), item.symbol);
    button->setCheckable(true);
    rail->addWidget(button);
    m_navigation->addButton(button, i++);
  }
  rail->addStretch();
#ifdef Q_OS_MACOS
  m_tray = navigationItem(text("Quick menu", "快捷菜单"), "tray");
#else
  m_tray = navigationItem(text("Tray menu", "托盘菜单"), "tray");
#endif
  rail->addWidget(m_tray);
  m_picker = DesktopUi::themePicker();
  m_picker->setObjectName("appearance");
  rail->addWidget(m_picker);
  connect(m_picker->findChild<QButtonGroup *>(), &QButtonGroup::idClicked, this, &DesktopShell::setTheme);
  connect(m_navigation, &QButtonGroup::idClicked, this, [this](int id) { selectPage(Page(id)); });
  connect(m_collapse, &QPushButton::clicked, this, [this] {
    m_isCollapsed = !m_isCollapsed;
    applyNavigation();
  });
  connect(m_tray, &QPushButton::clicked, this, [this] {
    Q_EMIT trayRequested(m_tray->mapToGlobal(QPoint(m_tray->width(), 0)));
  });
  return side;
}

void DesktopShell::applyNavigation()
{
  const bool isCompact = m_isCollapsed || width() < 860;
  const bool isDark = palette().window().color().lightness() < 128;
  const QColor muted(isDark ? "#bdc9db" : "#53637a");
  const QColor active(isDark ? "#86c2ff" : "#006ce7");
  m_brand->setVisible(!isCompact);
  const auto margins = m_side->layout()->contentsMargins();
  const int brandWidth = m_brand->sizeHint().width() + m_collapse->width() + 12;
  m_side->setFixedWidth(isCompact ? 74 : qMax(224, brandWidth + margins.left() + margins.right()));
  m_picker->setVisible(!isCompact);
  m_collapse->setIcon(DesktopUi::icon("panels", muted));
  m_collapse->setToolTip(m_isCollapsed ? text("Show sidebar", "展开侧栏") : text("Hide sidebar", "收起侧栏"));
  m_collapse->setAccessibleName(m_collapse->toolTip());
  m_collapse->setVisible(width() >= 860);
  auto buttons = m_navigation->buttons();
  buttons.append(m_tray);
  for (auto button : buttons) {
    button->setText(isCompact ? QString() : "  " + button->accessibleName());
    button->setIcon(DesktopUi::icon(button->property("symbol").toString(), button->isChecked() ? active : muted));
  }
}

void DesktopShell::setTheme(int index)
{
  m_theme = index;
  if (Settings::isWritable())
    Settings::setValue(Settings::Gui::DesktopTheme, index);
  DesktopUi::applyTheme(index);
  refreshStyle();
}

void DesktopShell::refreshStyle()
{
  DesktopUi::applyStyle(this, m_theme);
  DesktopUi::syncTheme(m_picker, m_theme);
  m_preferences->setThemeIndex(m_theme);
  applyNavigation();
  m_power->setIcon(DesktopUi::icon("power", palette().windowText().color()));
  if (m_menuButton)
    m_menuButton->setIcon(DesktopUi::icon("menu", palette().windowText().color()));
}
