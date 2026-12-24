/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QWidget>

class QPushButton;

class DeviceMap final : public QWidget
{
  Q_OBJECT

public:
  struct Node
  {
    static constexpr QPoint kUnplaced{-1, -1};
    QString name;
    QPoint cell = kUnplaced;
    bool isLocal = false;
    bool isHost = false;
    bool isOnline = false;
    bool operator==(const Node &) const = default;
  };

  explicit DeviceMap(QWidget *parent = nullptr);
  void setNodes(const QList<Node> &nodes, bool isGrid);
  QSize sizeHint() const override;
  QSize minimumSizeHint() const override;

  static void drawCanvas(QPainter &painter, const QRectF &bounds, const QPalette &palette);
  static void drawMonitor(QPainter &painter, const QRectF &bounds, bool isHost, bool isOnline = true);

Q_SIGNALS:
  void deviceActivated(const QString &name);
  void editRequested();

protected:
  void changeEvent(QEvent *event) override;
  void resizeEvent(QResizeEvent *event) override;
  void paintEvent(QPaintEvent *event) override;

private:
  class DeviceButton;
  void refreshAction();
  void arrangeDevices();
  void arrangeList();
  int listHeight() const;
  int screenRows() const;
  void drawListLabel(QPainter &painter) const;
  void drawConnections(QPainter &painter) const;

  QPushButton *m_editButton;
  QList<DeviceButton *> m_devices;
  QRect m_cells;
  int m_unplacedCount = 0;
  bool m_isGrid = false;
};
