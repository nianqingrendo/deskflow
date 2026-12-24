/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2008 Volker Lanz <vl@fidra.de>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "RemoveComputerWidget.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>

#include "ComputerSetupModel.h"
#include "ComputerSetupView.h"

void RemoveComputerWidget::dragEnterEvent(QDragEnterEvent *event)
{
  if (!qobject_cast<ComputerSetupView *>(event->source()) ||
      !event->mimeData()->hasFormat(ComputerSetupModel::mimeType())) {
    event->ignore();
    return;
  }
  event->acceptProposedAction();
}

void RemoveComputerWidget::dropEvent(QDropEvent *event)
{
  event->acceptProposedAction();
  click();
}
