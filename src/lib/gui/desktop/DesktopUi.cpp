/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DesktopUi.h"
#include "common/I18N.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
class Switch final : public QCheckBox
{
public:
  explicit Switch(const QString &name)
  {
    setAccessibleName(name);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_MacShowFocusRect, false);
    setCursor(Qt::PointingHandCursor);
    setFixedSize(44, 28);
  }

protected:
  bool hitButton(const QPoint &pos) const override { return rect().contains(pos); }

  void paintEvent(QPaintEvent *) override
  {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setOpacity(isEnabled() ? 1 : 0.48);
    if (hasFocus()) {
      painter.setPen(QPen(palette().highlight(), 1.5));
      painter.drawRoundedRect(QRectF(1, 1, 42, 26), 13, 13);
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(isChecked() ? QColor("#087aff") : QColor("#99a4b6"));
    painter.drawRoundedRect(QRectF(3, 3, 38, 22), 11, 11);
    painter.setBrush(Qt::white);
    painter.drawEllipse(QRectF(isChecked() != isRightToLeft() ? 21 : 5, 5, 18, 18));
  }
};

QLabel *badge(const QString &symbol)
{
  const auto hasPurple = symbol == "command" || symbol == "keyboard";
  const auto hasTeal = symbol == "retry" || symbol == "shield" || symbol == "mouse";
  auto label = new QLabel;
  label->setFixedSize(34, 34);
  label->setAlignment(Qt::AlignCenter);
  label->setProperty("df", hasPurple ? "violet" : hasTeal ? "teal" : "blue");
  label->setPixmap(DesktopUi::icon(symbol, Qt::white).pixmap(QSize(19, 19), qApp->devicePixelRatio()));
  return label;
}

QLabel *caption(const QString &value, const QString &role)
{
  auto label = new QLabel;
  label->setTextFormat(Qt::PlainText);
  label->setWordWrap(true);
  label->setText(value);
  label->setProperty("df", role);
  label->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  return label;
}
} // namespace

namespace DesktopUi {
QString text(const char *english, const char *chinese)
{
  if (I18N::currentLanguage().startsWith("zh"))
    return QString::fromUtf8(chinese);
  return QCoreApplication::translate("DesktopUi", english);
}

QIcon icon(const QString &name, const QColor &color)
{
  QIcon source(":/desktop/icons/" + name + ".svg");
  auto pixmap = source.pixmap(QSize(48, 48), 2.0);
  if (pixmap.isNull())
    return {};
  QPainter painter(&pixmap);
  painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
  painter.fillRect(pixmap.rect(), color);
  painter.end();
  QIcon result(pixmap);
  result.addPixmap(pixmap, QIcon::Selected);
  return result;
}

QLabel *heading(const QString &title)
{
  return caption(title, "heading");
}

QVBoxLayout *group(QVBoxLayout *outer)
{
  auto frame = new QFrame;
  frame->setProperty("df", "group");
  auto rows = new QVBoxLayout(frame);
  rows->setContentsMargins(18, 0, 18, 0);
  rows->setSpacing(0);
  outer->addWidget(frame);
  return rows;
}

QWidget *row(QVBoxLayout *group, const QString &title, const QString &subtitle, QWidget *control, const QString &symbol)
{
  if (group->count()) {
    auto line = new QFrame;
    line->setFixedHeight(1);
    line->setProperty("df", "rule");
    group->addWidget(line);
  }
  auto item = new QWidget;
  auto content = new QHBoxLayout(item);
  content->setContentsMargins(0, 12, 0, 12);
  content->setSpacing(14);
  if (!symbol.isEmpty())
    content->addWidget(badge(symbol));
  auto labels = new QVBoxLayout;
  labels->setSpacing(4);
  labels->addWidget(caption(title, "label"));
  if (!subtitle.isEmpty())
    labels->addWidget(caption(subtitle, "secondary"));
  content->addLayout(labels, 1);
  if (control) {
    if (control->accessibleName().isEmpty())
      control->setAccessibleName(title);
    content->addWidget(control);
  }
  item->setMinimumHeight(subtitle.isEmpty() ? 56 : 70);
  group->addWidget(item);
  return item;
}

QCheckBox *toggle(const QString &accessibleName)
{
  return new Switch(accessibleName);
}

QWidget *themePicker()
{
  auto frame = new QFrame;
  frame->setProperty("df", "themes");
  auto layout = new QHBoxLayout(frame);
  layout->setContentsMargins(3, 3, 3, 3);
  layout->setSpacing(2);
  auto group = new QButtonGroup(frame);
  const QStringList labels = {text("System", "跟随系统"), text("Light", "浅色"), text("Dark", "深色")};
  const QStringList names = {"system", "sun", "moon"};
  for (int i = 0; i < names.size(); ++i) {
    auto button = new QPushButton;
    button->setProperty("df", "theme");
    button->setProperty("symbol", names[i]);
    button->setIconSize(QSize(17, 17));
    button->setToolTip(labels[i]);
    button->setAccessibleName(labels[i]);
    button->setCheckable(true);
    button->setFixedHeight(29);
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    group->addButton(button, i);
    layout->addWidget(button);
  }
  return frame;
}

void syncTheme(QWidget *picker, int index)
{
  auto group = picker->findChild<QButtonGroup *>();
  if (auto button = group->button(index))
    button->setChecked(true);
  const bool isDark = index == 2 || (index == 0 && qApp->palette().window().color().lightness() < 128);
  for (auto button : group->buttons()) {
    const auto color = isDark ? "#c0ccde" : "#53657d";
    button->setIcon(icon(button->property("symbol").toString(), color));
  }
}
} // namespace DesktopUi
