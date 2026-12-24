/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2008 Volker Lanz <vl@fidra.de>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QPushButton>

class QWidget;
class QDragEnterEvent;
class QDropEvent;

class RemoveComputerWidget : public QPushButton
{
  Q_OBJECT

public:
  explicit RemoveComputerWidget(QWidget *parent) : QPushButton(parent)
  {
    setAutoDefault(false);
  }

  void dragEnterEvent(QDragEnterEvent *event) override;
  void dropEvent(QDropEvent *event) override;
};
