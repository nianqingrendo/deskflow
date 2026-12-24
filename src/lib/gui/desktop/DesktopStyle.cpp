/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DesktopUi.h"

#include <QApplication>
#include <QFile>
#include <QStyleHints>
#include <QWidget>

namespace DesktopUi {
void applyTheme(int index)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
  const auto mode = index == 2 ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light;
  QGuiApplication::styleHints()->setColorScheme(index == 0 ? Qt::ColorScheme::Unknown : mode);
#else
  Q_UNUSED(index)
#endif
}

void applyStyle(QWidget *root, int theme)
{
  const auto system = qApp->palette();
  const bool isDark = theme == 2 || (theme == 0 && system.color(QPalette::Window).lightness() < 128);
  auto palette = system;
  const QColor base(isDark ? "#1e2025" : "#ffffff");
  const QColor ink(isDark ? "#f2f5fa" : "#191f2b");
  const QColor accent(isDark ? "#81bcff" : "#0069e4");
  for (auto role : {QPalette::Window, QPalette::Base, QPalette::Button})
    palette.setColor(role, base);
  for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
    palette.setColor(QPalette::Active, role, ink);
    palette.setColor(QPalette::Inactive, role, ink);
  }
  palette.setColor(QPalette::Highlight, QColor("#087aff"));
  root->setPalette(palette);
  QFile file(":/desktop/style.qss");
  if (!file.open(QFile::ReadOnly)) {
    qWarning() << "Unable to load desktop stylesheet" << file.errorString();
    return;
  }
  QString style = QString::fromUtf8(file.readAll());
  style.replace("@base", base.name()).replace("@ink", ink.name()).replace("@accent", accent.name());
  style.replace("@side", isDark ? "#26282f" : "#f2f4f8");
  style.replace("@line", isDark ? "#3a414d" : "#dce5f2");
  style.replace("@muted", isDark ? "#b3bfd2" : "#5c6c84");
  style.replace("@dim", isDark ? "#383e49" : "#e5eaf1");
  style.replace("@hover", isDark ? "#303741" : "#eaf1fb");
  style.replace("@active", isDark ? "#203e60" : "#e0ecff");
  style.replace("@selected", isDark ? "#444c59" : "#ffffff");
  style.replace("@green", isDark ? "#5ee6b4" : "#007a55");
  style.replace("@success", isDark ? "#133c33" : "#e4f8ee");
  style.replace("@plate", isDark ? "#232832" : "#f6f9fe");
  root->setStyleSheet(style);
}
} // namespace DesktopUi
