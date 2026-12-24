/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QIcon>

class QCheckBox;
class QLabel;
class QVBoxLayout;

namespace DesktopUi {
QString text(const char *english, const char *chinese);
QIcon icon(const QString &name, const QColor &color);
QLabel *heading(const QString &title);
QVBoxLayout *group(QVBoxLayout *outer);
QWidget *row(
    QVBoxLayout *group, const QString &title, const QString &subtitle, QWidget *control, const QString &symbol = {}
);
QCheckBox *toggle(const QString &accessibleName);
QWidget *themePicker();
void syncTheme(QWidget *picker, int index);
void applyStyle(QWidget *root, int theme);
void applyTheme(int index);
} // namespace DesktopUi
