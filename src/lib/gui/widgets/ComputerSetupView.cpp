/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2025 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2012 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2008 Volker Lanz <vl@fidra.de>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "ComputerSetupView.h"

#include "ComputerSetupModel.h"
#include "NewComputerWidget.h"
#include "dialogs/ComputerSettingsDialog.h"
#include "gui/desktop/DesktopUi.h"
#include "gui/desktop/DeviceMap.h"

#include <QDrag>
#include <QDragEnterEvent>
#include <QHeaderView>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTimer>

namespace {
class ComputerDelegate final : public QStyledItemDelegate
{
public:
  using QStyledItemDelegate::QStyledItemDelegate;

  void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
  {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const bool isSelected = option.state.testAnyFlags(QStyle::State_Selected | QStyle::State_HasFocus);
    const bool isActive = isSelected || (option.state & QStyle::State_MouseOver);
    const auto bounds = option.rect.adjusted(5, 5, -5, -5);
    QColor accent(0x167cf3);
    if (isActive) {
      painter->setPen(QPen(accent, isSelected ? 2 : 1, isSelected ? Qt::SolidLine : Qt::DashLine));
      accent.setAlpha(isSelected ? 26 : 13);
      painter->setBrush(accent);
      painter->drawRoundedRect(bounds, 11, 11);
    }
    if (index.data().isValid()) {
      drawComputer(*painter, bounds, index, option);
    } else if (isActive) {
      const auto center = bounds.center();
      painter->setPen(QPen(QColor(0x167cf3), 2, Qt::SolidLine, Qt::RoundCap));
      painter->drawLine(center - QPoint(7, 0), center + QPoint(7, 0));
      painter->drawLine(center - QPoint(0, 7), center + QPoint(0, 7));
    }
    painter->restore();
  }

private:
  static void drawComputer(
      QPainter &painter, const QRect &bounds, const QModelIndex &index, const QStyleOptionViewItem &option
  )
  {
    auto font = option.font;
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    const QFontMetrics metrics(font);
    const auto labelHeight = metrics.height() + 6;
    const bool isServer = index.data(ComputerSetupModel::IsServerRole).toBool();
    DeviceMap::drawMonitor(painter, bounds.adjusted(8, 6, -8, -labelHeight - 4), isServer);

    const QRect label(bounds.left() + 5, bounds.bottom() - labelHeight, bounds.width() - 10, labelHeight);
    const auto suffix = isServer ? DesktopUi::text(" · Host", " · 主控") : QString();
    const auto available = label.width() - metrics.horizontalAdvance(suffix);
    const auto name = metrics.elidedText(index.data().toString(), Qt::ElideMiddle, available);
    painter.setPen(option.palette.text().color());
    painter.drawText(label, Qt::AlignCenter | Qt::TextSingleLine, name + suffix);
  }
};
} // namespace

ComputerSetupView::ComputerSetupView(QWidget *parent) : QTableView(parent)
{
  setItemDelegate(new ComputerDelegate(this));
  setDropIndicatorShown(true);
  setDragDropMode(DragDrop);
  setDragDropOverwriteMode(true);
  setSelectionMode(SingleSelection);
  setTabKeyNavigation(false);
  setMouseTracking(true);
  setShowGrid(false);
  setFrameShape(QFrame::NoFrame);
  setEditTriggers(NoEditTriggers);
  setHorizontalScrollMode(ScrollPerPixel);
  setVerticalScrollMode(ScrollPerPixel);
  horizontalHeader()->hide();
  verticalHeader()->hide();
  horizontalHeader()->setMinimumSectionSize(qMax(106, fontMetrics().height() * 6));
  verticalHeader()->setMinimumSectionSize(qMax(90, fontMetrics().height() * 5));
  horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  verticalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  setAccessibleName(DesktopUi::text("Computer layout", "屏幕布局"));
  connect(this, &QTableView::doubleClicked, this, &ComputerSetupView::editCurrent);
}

ComputerSetupModel *ComputerSetupView::model() const
{
  return qobject_cast<ComputerSetupModel *>(QTableView::model());
}

void ComputerSetupView::paintEvent(QPaintEvent *event)
{
  {
    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing);
    DeviceMap::drawCanvas(painter, QRectF(viewport()->rect()).adjusted(0.5, 0.5, -0.5, -0.5), palette());
  }
  QTableView::paintEvent(event);
}

void ComputerSetupView::editCurrent()
{
  const auto index = currentIndex();
  if (!index.isValid())
    return;
  ComputerSettingsDialog dialog(this, &model()->computer(index), &model()->m_computers);
  if (dialog.exec() == QDialog::Accepted)
    model()->notifyCellChanged(index);
}

void ComputerSetupView::removeCurrent()
{
  if (model()->removeComputer(currentIndex()))
    setFocus();
}

QModelIndex ComputerSetupView::destination(Qt::ArrowType direction) const
{
  const auto current = currentIndex();
  if (!current.isValid() || !current.data().isValid())
    return {};

  const int right = isRightToLeft() ? -1 : 1;
  switch (direction) {
  case Qt::LeftArrow:
    return current.siblingAtColumn(current.column() - right);
  case Qt::RightArrow:
    return current.siblingAtColumn(current.column() + right);
  case Qt::UpArrow:
    return current.siblingAtRow(current.row() - 1);
  case Qt::DownArrow:
    return current.siblingAtRow(current.row() + 1);
  default:
    return {};
  }
}

bool ComputerSetupView::canMove(Qt::ArrowType direction) const
{
  return destination(direction).isValid();
}

void ComputerSetupView::moveCurrent(Qt::ArrowType direction)
{
  const auto target = destination(direction);
  if (model()->moveComputer(currentIndex(), target)) {
    setCurrentIndex(target);
    setFocus();
  }
}

void ComputerSetupView::keyPressEvent(QKeyEvent *event)
{
  // macOS marks arrow keys as keypad input as well.
  const auto modifiers = event->modifiers() & ~Qt::KeypadModifier;
  if (modifiers == Qt::ShiftModifier) {
    switch (event->key()) {
    case Qt::Key_Left:
      return moveCurrent(Qt::LeftArrow);
    case Qt::Key_Right:
      return moveCurrent(Qt::RightArrow);
    case Qt::Key_Up:
      return moveCurrent(Qt::UpArrow);
    case Qt::Key_Down:
      return moveCurrent(Qt::DownArrow);
    }
  }

  if (modifiers == Qt::NoModifier) {
    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
      return editCurrent();
    case Qt::Key_Backspace:
    case Qt::Key_Delete:
      return removeCurrent();
    }
  }
  QTableView::keyPressEvent(event);
}

void ComputerSetupView::dragEnterEvent(QDragEnterEvent *event)
{
  if (event->source() == this || qobject_cast<NewComputerWidget *>(event->source()))
    QTableView::dragEnterEvent(event);
  else
    event->ignore();
}

void ComputerSetupView::dragMoveEvent(QDragMoveEvent *event)
{
  const auto target = indexAt(event->position().toPoint());
  const bool isInternal = event->source() == this;
  if (!target.isValid() || (isInternal ? target == currentIndex() : target.data().isValid())) {
    event->ignore();
    return;
  }
  QTableView::dragMoveEvent(event);
}

void ComputerSetupView::dropEvent(QDropEvent *event)
{
  const auto target = indexAt(event->position().toPoint());
  if (qobject_cast<NewComputerWidget *>(event->source())) {
    if (!target.isValid() || target.data().isValid()) {
      event->ignore();
      return;
    }
    setCurrentIndex(target);
    event->acceptProposedAction();
    QTimer::singleShot(0, this, &ComputerSetupView::editCurrent);
    return;
  }
  QTableView::dropEvent(event);
  if (event->isAccepted() && target.isValid())
    setCurrentIndex(target);
}

void ComputerSetupView::startDrag(Qt::DropActions)
{
  const auto index = currentIndex();
  if (!index.data().isValid())
    return;

  const QSize size(96, 72);
  QPixmap preview(size * devicePixelRatioF());
  preview.setDevicePixelRatio(devicePixelRatioF());
  preview.fill(Qt::transparent);
  const QRect bounds(QPoint(), size);
  QPainter painter(&preview);
  DeviceMap::drawMonitor(painter, bounds, index.data(ComputerSetupModel::IsServerRole).toBool());
  painter.end();

  auto *drag = new QDrag(this);
  drag->setPixmap(preview);
  drag->setMimeData(model()->mimeData({index}));
  drag->setHotSpot(bounds.center());
  drag->exec(Qt::MoveAction, Qt::MoveAction);
}
