/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "gui/desktop/DeviceMap.h"

#include "gui/desktop/DesktopUi.h"

#include <QAbstractButton>
#include <QEvent>
#include <QHash>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>

#include <algorithm>
#include <utility>

namespace {
constexpr int kMonitorWidth = 245;
constexpr int kMonitorHeight = 174;
constexpr int kPanelHeight = 146;
constexpr int kLabelHeight = 30;
constexpr int kDotSpacing = 16;
constexpr int kButtonMargin = 13;
constexpr int kListColumns = 3;
constexpr int kListRowHeight = 34;
constexpr int kListInset = 10;

bool isDark(const QPalette &palette)
{
  return palette.window().color().lightness() < 128;
}

QColor translucent(QColor color, int alpha)
{
  color.setAlpha(alpha);
  return color;
}

QColor offlineInk(const QPalette &palette)
{
  return isDark(palette) ? QColor(0xb3bfd2) : QColor(0x63768a);
}

QColor accentInk(const QPalette &palette)
{
  const auto color = palette.highlight().color();
  return isDark(palette) ? color.lighter(150) : color.darker(115);
}

void drawStand(QPainter &painter, bool isHost)
{
  painter.save();
  painter.translate(kMonitorWidth / 2.0, kPanelHeight);
  painter.scale(88, 5);
  QRadialGradient shadow(0, 5.6, 1);
  shadow.setColorAt(0, QColor(20, 34, 60, 75));
  shadow.setColorAt(1, Qt::transparent);
  painter.fillRect(QRectF(-1, 4.6, 2, 2), shadow);
  painter.restore();

  const qreal center = kMonitorWidth / 2.0;
  const qreal half = isHost ? 21 : 26;
  QLinearGradient neck(0, kPanelHeight, 0, kMonitorHeight);
  neck.setColorAt(0, isHost ? 0x24292e : 0x707680);
  neck.setColorAt(0.45, isHost ? 0x565b65 : 0xc0c5cf);
  neck.setColorAt(0.94, isHost ? 0x323841 : 0xf5f6fa);
  painter.setBrush(neck);
  painter.drawPolygon(QPolygonF{
      {center - half + 2, 145}, {center + half - 2, 145}, {center + half - 1, 165},
      {center + half, 172}, {center - half, 172}, {center - half + 1, 165}
  });

  const qreal reach = isHost ? 49 : 37;
  const qreal top = isHost ? 169 : 170;
  QLinearGradient base(0, top, 0, kMonitorHeight);
  base.setColorAt(0, isHost ? 0x656a75 : 0xeff3fa);
  base.setColorAt(1, isHost ? 0x262d33 : 0x9198a4);
  QPainterPath foot;
  foot.moveTo(center - reach, kMonitorHeight);
  foot.quadTo(center - reach, top, center, top);
  foot.quadTo(center + reach, top, center + reach, kMonitorHeight);
  foot.closeSubpath();
  painter.fillPath(foot, base);
}

void drawFrame(QPainter &painter, bool isHost)
{
  const QRectF frame(0, 0, kMonitorWidth, kPanelHeight);
  for (int i = 1; i <= 6; ++i) {
    painter.setBrush(QColor(15, 24, 46, 8));
    painter.drawRoundedRect(frame.adjusted(-i, 3 - i, i, i + 3), 10 + i, 10 + i);
  }
  QLinearGradient bezel(frame.topLeft(), frame.bottomRight());
  bezel.setColorAt(0, isHost ? 0x82868d : 0xd6d7de);
  bezel.setColorAt(0.4, isHost ? 0x292d32 : 0x969ca7);
  bezel.setColorAt(1, isHost ? 0x979ea7 : 0xc6c9d1);
  painter.setBrush(bezel);
  painter.drawRoundedRect(frame, 10, 10);
  painter.setBrush(QColor(0x111317));
  painter.drawRoundedRect(frame.adjusted(1, 1, -1, -1), 9, 9);
  painter.setBrush(QColor(0x34363f));
  painter.drawEllipse(QPointF(frame.center().x(), 3.5), 1.5, 1.5);
}

void drawWallpaper(QPainter &painter, bool isHost, bool isOnline)
{
  static const QIcon host(QStringLiteral(":/desktop/art/host.svg"));
  static const QIcon peer(QStringLiteral(":/desktop/art/peer.svg"));
  const QRectF screen(6.5, 7, 232, 132);
  QPainterPath clip;
  clip.addRoundedRect(screen, 3.5, 3.5);
  painter.setClipPath(clip, Qt::IntersectClip);
  const auto &image = isHost ? host : peer;
  const auto mode = isOnline ? QIcon::Normal : QIcon::Disabled;
  const auto art = image.pixmap(QSize(400, 224), painter.device()->devicePixelRatioF(), mode);
  if (art.isNull()) {
    QLinearGradient fallback(screen.topLeft(), screen.bottomRight());
    fallback.setColorAt(0, isHost ? 0x6cafff : 0xf5a072);
    fallback.setColorAt(1, isHost ? 0x135ac7 : 0x974db7);
    painter.fillRect(screen, fallback);
  } else {
    painter.drawPixmap(screen, art, art.rect());
  }
  if (!isOnline)
    painter.fillRect(screen, QColor(18, 24, 33, 120));
}

} // namespace

void DeviceMap::drawCanvas(QPainter &painter, const QRectF &bounds, const QPalette &palette)
{
  const bool hasDarkBackground = isDark(palette);
  const QColor accent = palette.highlight().color();
  const QColor edge = hasDarkBackground ? QColor(0x3a414f) : QColor(0xdce4ef);
  const QColor panel = hasDarkBackground ? QColor(0x242933) : QColor(0xf6f9fd);
  QLinearGradient surface(bounds.topLeft(), bounds.bottomRight());
  surface.setColorAt(0, panel);
  surface.setColorAt(1, hasDarkBackground ? 0x202631 : 0xf0f5fb);
  painter.save();
  QPainterPath path;
  path.addRoundedRect(bounds, 15, 15);
  painter.setClipPath(path);
  painter.fillPath(path, surface);
  const int columns = qCeil(bounds.width() / kDotSpacing);
  const int rows = qCeil(bounds.height() / kDotSpacing);
  const QPointF start = bounds.center() - QPointF(columns, rows) * (kDotSpacing / 2);
  QPolygonF dots;
  dots.reserve((columns + 1) * (rows + 1));
  for (int y = 0; y <= rows; ++y) {
    for (int x = 0; x <= columns; ++x)
      dots << start + QPointF(x, y) * kDotSpacing;
  }
  painter.setPen(QPen(translucent(accent, hasDarkBackground ? 84 : 58), 1.8, Qt::SolidLine, Qt::RoundCap));
  painter.drawPoints(dots);
  QRadialGradient shade(bounds.center(), bounds.width() * 0.58);
  shade.setColorAt(0.4, translucent(panel, 0));
  shade.setColorAt(1, translucent(panel, 195));
  painter.fillPath(path, shade);
  painter.restore();
  painter.strokePath(path, QPen(edge));
}

namespace {
QString deviceIcon(bool isLocal)
{
  if (isLocal) {
#if defined(Q_OS_MACOS)
    return QStringLiteral("apple");
#elif defined(Q_OS_WIN)
    return QStringLiteral("win");
#endif
  }
  return QStringLiteral("screens");
}

QString deviceRole(const DeviceMap::Node &node)
{
  if (node.isHost && node.isLocal)
    return DesktopUi::text("This host", "本机主控");
  if (node.isHost)
    return DesktopUi::text("Host", "主控");
  if (node.isLocal)
    return DesktopUi::text("Local", "本机");
  return DesktopUi::text("Client", "客户端");
}

QString deviceState(const DeviceMap::Node &node)
{
  return node.isOnline ? DesktopUi::text("Online", "在线") : DesktopUi::text("Offline", "离线");
}
} // namespace

void DeviceMap::drawMonitor(QPainter &painter, const QRectF &bounds, bool isHost, bool isOnline)
{
  if (bounds.isEmpty())
    return;
  const auto scale = qMin(bounds.width() / kMonitorWidth, bounds.height() / kMonitorHeight);
  painter.save();
  painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  painter.setPen(Qt::NoPen);
  painter.translate(bounds.center());
  painter.scale(scale, scale);
  painter.translate(-kMonitorWidth / 2.0, -kMonitorHeight / 2.0);
  drawStand(painter, isHost);
  drawFrame(painter, isHost);
  drawWallpaper(painter, isHost, isOnline);
  painter.restore();
}

class DeviceMap::DeviceButton final : public QAbstractButton
{
public:
  explicit DeviceButton(DeviceMap *map) : QAbstractButton(map)
  {
    setAttribute(Qt::WA_Hover);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    connect(this, &QAbstractButton::clicked, map, [this, map] {
      const auto name = m_node.name;
      Q_EMIT map->deviceActivated(name);
    });
  }

  void setNode(const Node &node)
  {
    m_node = node;
    refreshLabel();
  }

  void refreshLabel()
  {
    const auto title = QStringLiteral("%1 · %2 · %3").arg(m_node.name, deviceRole(m_node), deviceState(m_node));
    const auto key = m_node.isOnline ? deviceIcon(m_node.isLocal) : QStringLiteral("disconnected");
    const auto color = key == QStringLiteral("apple") ? palette().windowText().color() : accentInk(palette());
    m_icon = DesktopUi::icon(key, m_node.isOnline ? color : offlineInk(palette()));
    setAccessibleName(title);
    setAccessibleDescription(DesktopUi::text("Open device settings", "打开设备设置"));
    setToolTip(QStringLiteral("<qt>%1</qt>").arg(title.toHtmlEscaped()));
    update();
  }

  const Node &node() const
  {
    return m_node;
  }

  void place(const QPointF &center, const QSizeF &slot, qreal maxWidth)
  {
    const bool isCompact = slot.height() < 140 || slot.width() < 150;
    const int labelHeight = isCompact ? 22 : kLabelHeight;
    const int gap = isCompact ? 3 : 12;
    const qreal available = qMax(0.0, slot.height() - labelHeight - gap);
    const qreal scale = qMin(maxWidth / kMonitorWidth, available / kMonitorHeight);
    const qreal screenWidth = kMonitorWidth * scale;
    const qreal screenHeight = kMonitorHeight * scale;
    const qreal captionWidth = qMin(slot.width() - 6, qMax(194.0, screenWidth + 14));
    const qreal total = screenHeight + gap + labelHeight;
    const int left = qRound(center.x() - captionWidth / 2);
    const int top = qRound(center.y() - total / 2) - 6;
    setGeometry(left, top, qRound(captionWidth), qRound(total) + 6);
    m_monitor = QRectF((width() - screenWidth) / 2, 6, screenWidth, screenHeight);
    m_label = QRect(1, height() - labelHeight, width() - 2, labelHeight);
    update();
  }

  void placeInList(const QRect &area)
  {
    setGeometry(area);
    m_monitor = {};
    m_label = rect().adjusted(3, 4, -3, -4);
    update();
  }

  QRectF panel() const
  {
    QRectF panel = m_monitor.translated(pos());
    panel.setHeight(panel.height() * kPanelHeight / kMonitorHeight);
    return panel;
  }

protected:
  void keyPressEvent(QKeyEvent *event) override
  {
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
      click();
      return;
    }
    QAbstractButton::keyPressEvent(event);
  }

  void paintEvent(QPaintEvent *) override
  {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto screen = m_monitor.translated(0, isDown() ? 1 : underMouse() ? -2 : 0);
    DeviceMap::drawMonitor(painter, screen, m_node.isHost, m_node.isOnline);
    if (m_monitor.isEmpty() && (underMouse() || isDown())) {
      painter.setPen(Qt::NoPen);
      painter.setBrush(translucent(palette().highlight().color(), isDown() ? 45 : 25));
      painter.drawRoundedRect(rect(), 7, 7);
    }
    if (hasFocus()) {
      painter.setPen(QPen(palette().highlight(), 2));
      painter.setBrush(Qt::NoBrush);
      const auto focus = screen.isEmpty() ? QRectF(rect()).adjusted(2, 2, -2, -2) : screen.adjusted(-2, -2, 2, 2);
      painter.drawRoundedRect(focus, 9, 9);
    }
    drawCaption(painter);
  }

private:
  void drawTag(QPainter &painter, const QRect &bounds, const QString &role) const
  {
    const bool hasDarkBackground = isDark(palette());
    painter.setPen(Qt::NoPen);
    painter.setBrush(hasDarkBackground ? QColor(0x3a4555) : QColor(0xe4ebf4));
    painter.drawRoundedRect(bounds, 5, 5);
    painter.setPen(hasDarkBackground ? QColor(0xd3ddeb) : QColor(0x4d6077));
    painter.drawText(bounds, Qt::AlignCenter, role);
  }

  void drawCaption(QPainter &painter) const
  {
    const bool isCompact = m_label.height() < kLabelHeight || width() < 150;
    const auto accent = accentInk(palette());
    const auto foreground = palette().windowText().color();
    QString state = m_node.isOnline ? deviceRole(m_node) : deviceState(m_node);
    if (m_node.isHost && m_node.isLocal && width() < 128)
      state = DesktopUi::text("Host", "主控");
    if (!m_node.isOnline && width() >= 200)
      state = QStringLiteral("%1 · %2").arg(deviceRole(m_node), state);
    QFont labelFont = font();
    labelFont.setWeight(QFont::Medium);
    labelFont.setPixelSize(11);
    const int tagWidth = QFontMetrics(labelFont).horizontalAdvance(state) + 12;
    const bool hasTag = m_label.width() >= tagWidth + 52;
    const int iconSize = isCompact ? 13 : 16;
    const bool hasIcon = hasTag ? width() >= 128 : width() >= 90;
    const int inset = hasIcon ? iconSize + 6 : 0;
    const int reserve = inset + (hasTag ? tagWidth + 6 : 0);
    QFont nameFont = font();
    nameFont.setPixelSize(isCompact ? 12 : 15);
    nameFont.setWeight(QFont::DemiBold);
    const QFontMetrics metrics(nameFont);
    const auto name = metrics.elidedText(m_node.name, Qt::ElideMiddle, qMax(0, m_label.width() - reserve));
    const int textWidth = metrics.horizontalAdvance(name);
    const int x = (width() - reserve - textWidth) / 2;
    const int y = m_label.center().y();
    if (hasIcon)
      m_icon.paint(&painter, x, y - iconSize / 2, iconSize, iconSize);
    painter.setFont(nameFont);
    painter.setPen(underMouse() ? accent : foreground);
    painter.drawText(QRect(x + inset, m_label.y(), textWidth, m_label.height()), Qt::AlignCenter, name);
    if (hasTag) {
      painter.setFont(labelFont);
      drawTag(painter, QRect(x + inset + textWidth + 6, y - 9, tagWidth, 19), state);
    }
  }

  Node m_node;
  QIcon m_icon;
  QRectF m_monitor;
  QRect m_label;
};

DeviceMap::DeviceMap(QWidget *parent) : QWidget(parent), m_editButton(new QPushButton(this))
{
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  m_editButton->setProperty("df", "button");
  m_editButton->setFocusPolicy(Qt::StrongFocus);
  m_editButton->setIconSize(QSize(14, 14));
  m_editButton->setCursor(Qt::PointingHandCursor);
  m_editButton->setAutoDefault(false);
  connect(m_editButton, &QPushButton::clicked, this, &DeviceMap::editRequested);
  refreshAction();
}

void DeviceMap::refreshAction()
{
  setAccessibleName(
      m_isGrid ? DesktopUi::text("Screen layout", "屏幕布局") : DesktopUi::text("Connection diagram", "连接示意")
  );
  const auto label = m_isGrid ? DesktopUi::text("Edit layout", "调整布局") : DesktopUi::text("Connection", "连接设置");
  const auto key = m_isGrid ? QStringLiteral("move") : QStringLiteral("settings");
  m_editButton->setText(label);
  m_editButton->setIcon(DesktopUi::icon(key, palette().windowText().color()));
  m_editButton->setToolTip(
      m_isGrid ? label : DesktopUi::text("Connection diagram. Arrange screens on the host.", "连接示意图，屏幕位置由主控端设置")
  );
}

void DeviceMap::setNodes(const QList<Node> &nodes, bool isGrid)
{
  QList<Node> ordered = nodes;
  if (isGrid) {
    std::stable_sort(ordered.begin(), ordered.end(), [](const Node &a, const Node &b) {
      if (a.cell == Node::kUnplaced || b.cell == Node::kUnplaced)
        return a.cell != Node::kUnplaced;
      return a.cell.y() == b.cell.y() ? a.cell.x() < b.cell.x() : a.cell.y() < b.cell.y();
    });
  } else {
    // Clients know the host, but not the server's screen coordinates.
    std::stable_partition(ordered.begin(), ordered.end(), [](const Node &node) { return node.isHost; });
    for (qsizetype i = 0; i < ordered.size(); ++i)
      ordered[i].cell = QPoint(int(i), 0);
  }

  if (m_isGrid == isGrid && std::equal(
          ordered.cbegin(), ordered.cend(), m_devices.cbegin(), m_devices.cend(),
          [](const Node &node, const DeviceButton *device) { return node == device->node(); }
      ))
    return;

  m_isGrid = isGrid;
  refreshAction();
  while (m_devices.size() > ordered.size()) {
    auto *button = m_devices.takeLast();
    button->hide();
    button->deleteLater();
  }
  m_cells = {};
  m_unplacedCount = 0;
  for (qsizetype i = 0; i < ordered.size(); ++i) {
    if (i == m_devices.size())
      m_devices.append(new DeviceButton(this));
    const auto &node = ordered.at(i);
    if (node.cell == Node::kUnplaced)
      ++m_unplacedCount;
    else
      m_cells = m_cells.united(QRect(node.cell, QSize(1, 1)));
    m_devices.at(i)->setNode(node);
    m_devices.at(i)->show();
  }
  updateGeometry();
  arrangeDevices();
}

QSize DeviceMap::sizeHint() const
{
  return QSize(744, 293).expandedTo(minimumSizeHint());
}

QSize DeviceMap::minimumSizeHint() const
{
  return QSize(280, qMax(205, 68 + 54 * screenRows() + listHeight()));
}

int DeviceMap::screenRows() const
{
  return m_cells.isEmpty() ? (m_unplacedCount + kListColumns - 1) / kListColumns : m_cells.height();
}

int DeviceMap::listHeight() const
{
  if (m_cells.isEmpty() || !m_unplacedCount)
    return 0;
  const int rows = (m_unplacedCount + kListColumns - 1) / kListColumns;
  return kListInset + rows * kListRowHeight;
}

void DeviceMap::arrangeList()
{
  if (!listHeight())
    return;
  const int left = qMin(120, width() / 3);
  const int top = height() - listHeight();
  const int columnWidth = (width() - left - kListInset) / qMin(kListColumns, m_unplacedCount);
  for (int i = 0; i < m_unplacedCount; ++i) {
    const int x = left + (i % kListColumns) * columnWidth;
    const int y = top + (i / kListColumns) * kListRowHeight;
    auto *button = m_devices.at(m_devices.size() - m_unplacedCount + i);
    button->placeInList(QRect(x, y, columnWidth - 2, kListRowHeight - 2));
  }
}

void DeviceMap::arrangeDevices()
{
  const QSize action = m_editButton->sizeHint().expandedTo(QSize(90, 29));
  m_editButton->setGeometry(width() - action.width() - 14, kButtonMargin, action.width(), action.height());
  update();
  if (m_devices.isEmpty())
    return;

  arrangeList();
  const int columns = m_cells.isEmpty() ? qMin(kListColumns, m_unplacedCount) : m_cells.width();
  const int rows = screenRows();
  const qreal leftMargin = width() < 600 ? 8 : 18;
  const qreal top = m_editButton->geometry().bottom() + 9;
  const qreal bottomMargin = rows > 1 || listHeight() ? 12 : 26;
  const qreal areaHeight = qMax(1.0, height() - top - bottomMargin - listHeight());
  const qreal stride = qMin(353.0, (width() - 2 * leftMargin) / columns);
  const qreal rowHeight = areaHeight / rows;
  const qreal slotHeight = rowHeight - (rows > 1 ? 9 : 0);
  const qreal left = (width() - stride * columns) / 2;
  const qreal fraction = columns == 2 ? 0.70 : 0.80;
  const qreal maxWidth = qMin(qreal(kMonitorWidth), stride * fraction);
  const qsizetype count = m_devices.size() - (listHeight() ? m_unplacedCount : 0);
  for (int i = 0; i < count; ++i) {
    auto *device = m_devices.at(i);
    const QPoint cell = m_cells.isEmpty() ? QPoint(i % columns, i / columns) : device->node().cell - m_cells.topLeft();
    const QPointF center(left + (cell.x() + 0.5) * stride, top + (cell.y() + 0.5) * rowHeight);
    device->place(center, QSizeF(stride, slotHeight), maxWidth);
  }
}

void DeviceMap::resizeEvent(QResizeEvent *event)
{
  QWidget::resizeEvent(event);
  arrangeDevices();
}

void DeviceMap::changeEvent(QEvent *event)
{
  QWidget::changeEvent(event);
  if (event->type() == QEvent::PaletteChange || event->type() == QEvent::LanguageChange) {
    refreshAction();
    for (auto *device : std::as_const(m_devices))
      device->refreshLabel();
    arrangeDevices();
  }
}

namespace {
void drawLink(QPainter &painter, const QLineF &wire, const QPalette &palette, bool isConnected, bool hasBridge)
{
  if (wire.length() < 4)
    return;
  const auto ink = isConnected ? accentInk(palette) : offlineInk(palette);
  painter.setPen(QPen(translucent(ink, isConnected ? 156 : 112), 1.6, Qt::DashLine));
  painter.drawLine(wire);
  if (!hasBridge || wire.length() < 32)
    return;

  const auto center = wire.center().toPoint();
  const int radius = wire.length() < 60 ? 14 : 19;
  painter.setPen(Qt::NoPen);
  painter.setBrush(translucent(ink, 18));
  painter.drawEllipse(center + QPoint(0, 2), radius + 2, radius + 2);
  painter.setBrush(isDark(palette) ? QColor(0x303640) : QColor(Qt::white));
  painter.setPen(QPen(translucent(ink, 50), 1));
  painter.drawEllipse(center, radius, radius);
  const auto icon = isConnected ? QStringLiteral("swap") : QStringLiteral("disconnected");
  DesktopUi::icon(icon, ink).paint(&painter, center.x() - 9, center.y() - 9, 18, 18);
}
} // namespace

void DeviceMap::drawConnections(QPainter &painter) const
{
  QHash<QPoint, const DeviceButton *> cells;
  for (const auto *device : m_devices) {
    if (device->node().cell != Node::kUnplaced)
      cells.insert(device->node().cell, device);
  }

  for (const auto *device : std::as_const(cells)) {
    const auto &node = device->node();
    const auto panel = device->panel();
    if (const auto *right = cells.value(node.cell + QPoint(1, 0))) {
      const QLineF wire(panel.right(), panel.center().y(), right->panel().left(), panel.center().y());
      drawLink(painter, wire, palette(), node.isOnline && right->node().isOnline, m_devices.size() == 2);
    }
    if (const auto *below = cells.value(node.cell + QPoint(0, 1))) {
      const auto x = panel.center().x();
      const auto y = device->geometry().bottom() + 1;
      const auto end = below->panel().top();
      if (end > y)
        drawLink(painter, QLineF(x, y, x, end), palette(), node.isOnline && below->node().isOnline, false);
    }
  }
}

void DeviceMap::drawListLabel(QPainter &painter) const
{
  if (!m_unplacedCount)
    return;
  const auto accent = palette().windowText().color();
  const bool hasList = listHeight() > 0;
  const int top = hasList ? height() - listHeight() : kButtonMargin;
  if (hasList) {
    painter.setPen(translucent(accent, 40));
    painter.drawLine(16, top - 3, width() - 16, top - 3);
  }
  const auto caption = hasList ? DesktopUi::text("Unplaced", "未设置位置") : DesktopUi::text("Devices", "设备列表");
  painter.setPen(translucent(accent, 190));
  auto font = painter.font();
  font.setPixelSize(12);
  painter.setFont(font);
  painter.drawText(QRect(16, top, width() / 3 - 16, kListRowHeight), Qt::AlignLeft | Qt::AlignVCenter, caption);
}

void DeviceMap::paintEvent(QPaintEvent *)
{
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);
  drawCanvas(painter, QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), palette());
  if (m_devices.isEmpty()) {
    painter.setPen(palette().windowText().color());
    painter.drawText(rect(), Qt::AlignCenter, DesktopUi::text("No devices configured", "尚未配置设备"));
  } else {
    drawConnections(painter);
    drawListLabel(painter);
  }
}
