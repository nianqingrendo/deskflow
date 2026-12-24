/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QWidget>

class VersionChecker;
class QCheckBox;
class QLabel;
class QPushButton;

class UpdatePage final : public QWidget
{
  Q_OBJECT
public:
  explicit UpdatePage(VersionChecker &checker);
  void refresh();

Q_SIGNALS:
  void releasesRequested();

private:
  QString statusText() const;
  VersionChecker &m_checker;
  QLabel *m_status;
  QCheckBox *m_auto;
  QPushButton *m_check;
};
