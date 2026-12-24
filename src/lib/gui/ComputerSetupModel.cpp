/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2025 - 2026 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2012 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2008 Volker Lanz <vl@fidra.de>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "ComputerSetupModel.h"

#include "common/Constants.h"
#include "gui/config/Computer.h"
#include "gui/desktop/DesktopUi.h"

#include <QIODevice>
#include <QMimeData>

const QString ComputerSetupModel::m_MimeType = "application/x-deskflow-computer";

ComputerSetupModel::ComputerSetupModel(ComputerList &computers, int numColumns, int numRows)
    : QAbstractTableModel(nullptr),
      m_computers(computers),
      m_NumColumns(numColumns),
      m_NumRows(numRows)
{
  // bound the grid so that multiplying columns by rows cannot overflow.
  if (m_NumColumns < 1 || m_NumColumns > kMaxGridSize || m_NumRows < 1 || m_NumRows > kMaxGridSize) {
    qCritical("grid size out of bounds: %d columns x %d rows", m_NumColumns, m_NumRows);
    m_NumColumns = kServerGridWidth;
    m_NumRows = kServerGridHeight;
  }

  ensureCellCount();
}

void ComputerSetupModel::ensureCellCount()
{
  const int span = m_NumColumns * m_NumRows;
  if (span > m_computers.size()) {
    qCritical(
        "computer list too small for grid, computers: %lld, cells: %d", static_cast<long long>(m_computers.size()), span
    );
    m_computers.resize(span);
  }
}

bool ComputerSetupModel::isCell(const QModelIndex &index) const
{
  return index.model() == this && hasIndex(index.row(), index.column());
}

QVariant ComputerSetupModel::data(const QModelIndex &index, int role) const
{
  if (!isCell(index))
    return {};

  const auto &item = computer(index);
  if (item.isNull()) {
    if (role == Qt::AccessibleTextRole || role == Qt::ToolTipRole)
      return DesktopUi::text("Empty. Double-click or press Enter to add a computer.", "空位，双击或按回车添加设备");
    return {};
  }

  switch (role) {
  case Qt::DecorationRole:
    return item.pixmap();

  case Qt::ToolTipRole:
    return DesktopUi::text(
               "<b>%1</b><br>Double-click to edit. Drag or use Shift + arrows to move.",
               "<b>%1</b><br>双击编辑，拖动或按 Shift + 方向键移动"
    ).arg(item.name().toHtmlEscaped());

  case Qt::AccessibleTextRole:
    return item.isServer() ? DesktopUi::text("%1, server", "%1，主控电脑").arg(item.name()) : item.name();

  case IsServerRole:
    return item.isServer();

  case Qt::DisplayRole:
    return item.name();

  default:
    break;
  }
  return QVariant();
}

Qt::ItemFlags ComputerSetupModel::flags(const QModelIndex &index) const
{
  if (!isCell(index))
    return Qt::NoItemFlags;

  const auto common = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDropEnabled;
  return computer(index).isNull() ? common : common | Qt::ItemIsDragEnabled;
}

Qt::DropActions ComputerSetupModel::supportedDropActions() const
{
  return Qt::MoveAction | Qt::CopyAction;
}

QStringList ComputerSetupModel::mimeTypes() const
{
  return QStringList() << m_MimeType;
}

QMimeData *ComputerSetupModel::mimeData(const QModelIndexList &indexes) const
{
  auto *pMimeData = new QMimeData();
  QByteArray encodedData;

  QDataStream stream(&encodedData, QIODevice::WriteOnly);

  for (const QModelIndex &index : indexes) {
    if (isCell(index) && !computer(index).isNull())
      stream << index.column() << index.row() << computer(index);
  }

  pMimeData->setData(m_MimeType, encodedData);

  return pMimeData;
}

bool ComputerSetupModel::dropMimeData(
    const QMimeData *data, Qt::DropAction action, int row, int column, const QModelIndex &parent
)
{
  if (action == Qt::IgnoreAction)
    return true;

  if (!data || !data->hasFormat(m_MimeType))
    return false;

  if (!isCell(parent) || row != -1 || column != -1)
    return false;

  QByteArray encodedData = data->data(m_MimeType);
  QDataStream stream(&encodedData, QIODevice::ReadOnly);

  int sourceColumn = -1;
  int sourceRow = -1;

  stream >> sourceColumn >> sourceRow;
  if (stream.status() != QDataStream::Ok)
    return false;

  if (sourceRow != -1 || sourceColumn != -1)
    return action == Qt::MoveAction && moveComputer(index(sourceRow, sourceColumn), parent);

  if (action != Qt::CopyAction || !computer(parent).isNull())
    return false;
  Computer droppedComputer;
  stream >> droppedComputer;
  if (stream.status() != QDataStream::Ok || droppedComputer.isNull() || droppedComputer.isServer())
    return false;

  computer(parent) = droppedComputer;
  notifyCellChanged(parent);
  return true;
}

bool ComputerSetupModel::moveComputer(const QModelIndex &from, const QModelIndex &to)
{
  if (!isCell(from) || !isCell(to) || from == to || computer(from).isNull())
    return false;

  std::swap(computer(from), computer(to));
  Q_EMIT dataChanged(from, from);
  notifyCellChanged(to);
  return true;
}

bool ComputerSetupModel::removeComputer(const QModelIndex &index)
{
  if (!isCell(index) || computer(index).isNull() || computer(index).isServer())
    return false;

  computer(index) = Computer();
  notifyCellChanged(index);
  return true;
}

QModelIndex ComputerSetupModel::addComputer(const Computer &newComputer)
{
  if (newComputer.isNull() || isFull())
    return {};

  m_computers.addComputerByPriority(newComputer);
  const auto offset = m_computers.indexOf(newComputer);
  const auto cell = index(offset / m_NumColumns, offset % m_NumColumns);
  notifyCellChanged(cell);
  return cell;
}

void ComputerSetupModel::notifyCellChanged(const QModelIndex &index)
{
  Q_EMIT dataChanged(index, index);
  Q_EMIT computersChanged();
}

bool ComputerSetupModel::isFull() const
{
  auto emptyComputer = std::ranges::find_if(m_computers, [](const Computer &item) { return item.isNull(); });
  return (static_cast<QList<Computer>::const_iterator>(emptyComputer) == m_computers.cend());
}
