/*
 * Deskflow 设备配置的初始化、加载与持久化。
 * SPDX-FileCopyrightText: (C) 2025 - 2026 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2012 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2008 Volker Lanz <vl@fidra.de>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "Computer.h"
#include "common/Settings.h"
#include "config/ComputerConfig.h"

using enum ComputerConfig::SwitchCorner;
using enum ComputerConfig::Fix;

Computer::Computer(const QString &name)
{
  setName(name);
}

void Computer::loadSettings(QSettingsProxy &settings)
{
  const auto name = settings.value("name").toString();
  m_Name = name;

  if (name.isEmpty())
    return;

  loadModifiers(name);
  setSwitchCornerSize(Settings::value(Settings::Computer::SwitchCornerSize.arg(name)).toInt());

  m_SwitchCorners[static_cast<int>(TopLeft)] =
      Settings::value(Settings::Computer::SwitchCornerTopLeft.arg(name)).toBool();
  m_SwitchCorners[static_cast<int>(TopRight)] =
      Settings::value(Settings::Computer::SwitchCornerTopRight.arg(name)).toBool();
  m_SwitchCorners[static_cast<int>(BottomLeft)] =
      Settings::value(Settings::Computer::SwitchCornerBottomLeft.arg(name)).toBool();
  m_SwitchCorners[static_cast<int>(BottomRight)] =
      Settings::value(Settings::Computer::SwitchCornerBottomRight.arg(name)).toBool();

  m_Fixes[static_cast<int>(CapsLock)] = Settings::value(Settings::Computer::HalfDuplexCapsLock.arg(name)).toBool();
  m_Fixes[static_cast<int>(NumLock)] = Settings::value(Settings::Computer::HalfDuplexNumLock.arg(name)).toBool();
  m_Fixes[static_cast<int>(ScrollLock)] = Settings::value(Settings::Computer::HalfDuplexScrollLock.arg(name)).toBool();
  m_Fixes[static_cast<int>(XTest)] = Settings::value(Settings::Computer::XtestIsXineramaUnaware.arg(name)).toBool();

  m_Aliases = Settings::value(Settings::Computer::Aliases.arg(name)).toStringList();
}

void Computer::saveSettings(QSettingsProxy &settings) const
{
  const auto computerName = name();
  settings.setValue("name", computerName);

  if (computerName.isEmpty())
    return;

  Settings::setValue(Settings::Computer::Name.arg(computerName), computerName);
  Settings::setValue(Settings::Computer::Aliases.arg(computerName), m_Aliases);
  Settings::setValue(Settings::Computer::HalfDuplexCapsLock.arg(computerName), m_Fixes[static_cast<int>(CapsLock)]);
  Settings::setValue(Settings::Computer::HalfDuplexNumLock.arg(computerName), m_Fixes[static_cast<int>(NumLock)]);
  Settings::setValue(Settings::Computer::HalfDuplexScrollLock.arg(computerName), m_Fixes[static_cast<int>(ScrollLock)]);
  Settings::setValue(Settings::Computer::XtestIsXineramaUnaware.arg(computerName), m_Fixes[static_cast<int>(XTest)]);
  Settings::setValue(Settings::Computer::SwitchCornerSize.arg(computerName), switchCornerSize());
  Settings::setValue(
      Settings::Computer::SwitchCornerTopLeft.arg(computerName), m_SwitchCorners[static_cast<int>(TopLeft)]
  );
  Settings::setValue(
      Settings::Computer::SwitchCornerTopRight.arg(computerName), m_SwitchCorners[static_cast<int>(TopRight)]
  );
  Settings::setValue(
      Settings::Computer::SwitchCornerBottomLeft.arg(computerName), m_SwitchCorners[static_cast<int>(BottomLeft)]
  );
  Settings::setValue(
      Settings::Computer::SwitchCornerBottomRight.arg(computerName), m_SwitchCorners[static_cast<int>(BottomRight)]
  );

#ifdef Q_OS_WIN
  // 预览值不是用户选择，保持键值未设置，后续连接才能根据握手选择默认值。
  const bool automatic = m_autoModifiers && !isServer();
  Settings::setValue(Settings::Computer::AutomaticModifiers.arg(computerName), automatic);
  if (automatic)
    return;
#endif
  const auto &keys = Settings::Computer::ModifierKeys;
  for (qsizetype i = 0; i < keys.size(); ++i)
    Settings::setValue(keys.at(i).arg(computerName), valueToKeyboardModifierOption(m_Modifiers.at(i)));
}

void Computer::setName(const QString &name)
{
  if (isNull() && !name.isEmpty())
    loadModifiers(name);
  m_Name = name;
}

void Computer::loadModifiers(const QString &name)
{
#ifdef Q_OS_WIN
  m_autoModifiers = Settings::usesAutomaticModifiers(name);
#endif
  m_Modifiers = Settings::computerModifiers(name);
  m_Modifiers.append(static_cast<int>(KeyboardModifier::None));
}

QString Computer::screensSection() const
{
  return QStringLiteral("\t%1:\n").arg(name());
}

bool Computer::operator==(const Computer &computer) const
{
  return m_Name == computer.m_Name && m_Aliases == computer.m_Aliases && m_Modifiers == computer.m_Modifiers &&
         m_SwitchCorners == computer.m_SwitchCorners && m_SwitchCornerSize == computer.m_SwitchCornerSize &&
         m_Fixes == computer.m_Fixes && m_Swapped == computer.m_Swapped && m_isServer == computer.m_isServer &&
         m_autoModifiers == computer.m_autoModifiers;
}
