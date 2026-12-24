/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2025 Deskflow Developers
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2008 Volker Lanz <vl@fidra.de>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "NewComputerWidget.h"
#include "ComputerSetupModel.h"

#include <QApplication>
#include <QDrag>
#include <QMimeData>
#include <QMouseEvent>

NewComputerWidget::NewComputerWidget(QWidget *parent) : QPushButton(parent)
{
  setAutoDefault(false);
}

void NewComputerWidget::mousePressEvent(QMouseEvent *event)
{
  m_dragStart = event->pos();
  QPushButton::mousePressEvent(event);
}

void NewComputerWidget::mouseMoveEvent(QMouseEvent *event)
{
  if (!isDown() || !(event->buttons() & Qt::LeftButton) ||
      (m_dragStart - event->pos()).manhattanLength() < QApplication::startDragDistance()) {
    QPushButton::mouseMoveEvent(event);
    return;
  }
  setDown(false);

  //: Used as the hostname. Translation may not contain spaces
  Computer newComputer(tr("Unnamed"));

  QByteArray itemData;
  QDataStream dataStream(&itemData, QIODevice::WriteOnly);
  dataStream << -1 << -1 << newComputer;

  auto *pMimeData = new QMimeData;
  pMimeData->setData(ComputerSetupModel::mimeType(), itemData);

  auto *pDrag = new QDrag(this);
  pDrag->setMimeData(pMimeData);
  pDrag->setPixmap(newComputer.pixmap());
  pDrag->setHotSpot(QRect(QPoint(), newComputer.pixmap().deviceIndependentSize().toSize()).center());
  pDrag->exec(Qt::CopyAction, Qt::CopyAction);
}
