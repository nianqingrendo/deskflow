/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2012 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2008 Volker Lanz <vl@fidra.de>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QTableView>

class ComputerSetupModel;

class ComputerSetupView : public QTableView
{
  Q_OBJECT

public:
  explicit ComputerSetupView(QWidget *parent);
  ComputerSetupModel *model() const;
  void editCurrent();
  void removeCurrent();
  void moveCurrent(Qt::ArrowType direction);
  bool canMove(Qt::ArrowType direction) const;

protected:
  void paintEvent(QPaintEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;
  void dragEnterEvent(QDragEnterEvent *event) override;
  void dragMoveEvent(QDragMoveEvent *event) override;
  void dropEvent(QDropEvent *event) override;
  void startDrag(Qt::DropActions supportedActions) override;

private:
  QModelIndex destination(Qt::ArrowType direction) const;
};
