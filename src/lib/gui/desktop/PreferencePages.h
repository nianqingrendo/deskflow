/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QHash>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QVBoxLayout;
class ServerConfig;

class PreferencePages : public QWidget
{
  Q_OBJECT

public:
  explicit PreferencePages(QWidget *parent = nullptr);
  void selectPage(int index);
  void setServerConfig(const ServerConfig &config);
  void refresh(bool isServer);
  void setThemeIndex(int index);
  QCheckBox *quickToggle(const QString &key);

Q_SIGNALS:
  void settingsRequested();
  void clientRequested();
  void serverRequested();
  void connectionRequested();
  void coreRestartRequested();
  void preferencesChanged();
  void themeRequested(int index);

private:
  QWidget *keyboardPage();
  QWidget *clipboardPage();
  QWidget *generalPage();
  void addMappingRows(QVBoxLayout *layout);
  void addMouseRows(QVBoxLayout *layout);
  void addConnectionRows(QVBoxLayout *layout);
  void refreshMappings();
  void showSelectedMapping();
  void refreshConnection();
  void refreshClipboard();
  void refreshSwitchDelay();
  void saveSwitchDelay();
  void saveClipboardLimit();
  void saveToggle(const QString &key, bool isChecked);
  void applyChange(bool shouldRestart);
  QCheckBox *boundToggle(const QString &key, const QString &title);
  bool hasExternalConfig() const;

  const ServerConfig *m_config = nullptr;
  bool m_isServer = false;
  QHash<QString, QCheckBox *> m_toggles;
  QLabel *m_mappingHeading = nullptr;
  QLabel *m_mappingNote = nullptr;
  QLabel *m_mouseHeading = nullptr;
  QComboBox *m_devices = nullptr;
  QWidget *m_mappings = nullptr;
  QList<QLabel *> m_targets;
  QWidget *m_clientMouse = nullptr;
  QWidget *m_serverMouse = nullptr;
  QComboBox *m_delay = nullptr;
  QPushButton *m_roleOptions = nullptr;
  QWidget *m_sharing = nullptr;
  QWidget *m_managedSharing = nullptr;
  QLabel *m_managedBy = nullptr;
  QComboBox *m_limit = nullptr;
  QList<QPushButton *> m_names;
  QPushButton *m_remote = nullptr;
  QPushButton *m_port = nullptr;
  QWidget *m_clientConnection = nullptr;
  QWidget *m_serverConnection = nullptr;
  QWidget *m_theme = nullptr;
};
