/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "common/Settings.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

namespace GuiTestSettings {
#ifdef Q_OS_WIN
inline bool createPortableConfig(QObject &test)
{
  const auto file = Settings::portableSettingsFile();
  const auto directory = QFileInfo(file).absolutePath();
  if (!QDir().mkdir(directory)) {
    qWarning() << "Refusing to reuse a Windows settings directory:" << directory;
    return false;
  }

  QFile blank(file);
  if (!blank.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
    qWarning() << "Cannot create a blank portable settings file:" << blank.errorString();
    QDir().rmdir(directory);
    return false;
  }
  blank.close();
  QObject::connect(&test, &QObject::destroyed, [file, directory] {
    if (!QFile::remove(file) || !QDir().rmdir(directory))
      qWarning() << "Could not remove the temporary portable settings:" << directory;
  });
  return true;
}
#endif

inline bool initialize(QObject &test, const QTemporaryDir &workspace)
{
  if (!workspace.isValid())
    return false;
  const auto base = workspace.path().toLocal8Bit();
  if (!qputenv("XDG_STATE_HOME", base) || qEnvironmentVariable("XDG_STATE_HOME") != workspace.path())
    return false;

#ifdef Q_OS_WIN
  // Windows checks the executable directory before consulting the user's installed configuration.
  if (!createPortableConfig(test) || Settings::settingsFile() != Settings::portableSettingsFile())
    return false;
  QFile config(workspace.filePath("Deskflow.conf"));
  if (!config.open(QIODevice::WriteOnly | QIODevice::NewOnly))
    return false;
  config.close();
  Settings::setSettingsFile(config.fileName());
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
#else
  Q_UNUSED(test)
  if (!qputenv("XDG_CONFIG_HOME", base) || !QDir(workspace.path()).mkpath(kAppName))
    return false;
#endif
  return Settings::settingsFile().startsWith(workspace.path() + '/');
}
} // namespace GuiTestSettings
