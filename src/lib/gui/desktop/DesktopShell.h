/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "common/Enums.h"
#include "common/Settings.h"
#include <QElapsedTimer>
#include <QWidget>

class DeviceMap;
class PreferencePages;
class ServerConfig;
class UpdatePage;
class VersionChecker;
class QButtonGroup;
class QLabel;
class QMenu;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QVBoxLayout;

class DesktopShell final : public QWidget
{
  Q_OBJECT
public:
  enum Page { Overview, Layout, Keyboard, Clipboard, General, Updates };
  struct State
  {
    Settings::CoreMode mode;
    deskflow::core::ProcessState process;
    deskflow::core::ConnectionState connection;
    QStringList clients;
    bool isSecure;
    bool canRun;
  };
  DesktopShell(QWidget *connectionForm, const ServerConfig &config, VersionChecker &checker);
  PreferencePages *preferences() const { return m_preferences; }
  Page page() const { return m_page; }
  void selectPage(Page page);
  void sync(const State &state);
  void refreshStyle();
  void openMenu(QMenu *menu);

Q_SIGNALS:
  void layoutRequested(const QString &computerName);
  void connectionRequested();
  void powerRequested();
  void trayRequested(QPoint position);
  void menuRequested();
  void statusRequested(bool isVisible);
  void fingerprintRequested();
  void releasesRequested();

protected:
  void resizeEvent(QResizeEvent *event) override;

private:
  QWidget *sidebar();
  QWidget *header();
  QWidget *diagram();
  QWidget *shortcuts();
  void applyNavigation();
  void setTheme(int index);
  void updateDuration();
  void showDevice(const QString &name);
  void updateConnection(const State &state);
  const ServerConfig &m_config;
  Page m_page = Overview;
  bool m_isServer = false;
  bool m_isCollapsed = false;
  int m_theme;
  QButtonGroup *m_navigation;
  QWidget *m_side;
  QWidget *m_picker;
  QWidget *m_brand;
  QPushButton *m_collapse;
  QPushButton *m_tray;
  QPushButton *m_power;
  QPushButton *m_menuButton = nullptr;
  QLabel *m_title;
  QLabel *m_status;
  QLabel *m_elapsed;
  QPushButton *m_tls;
  QElapsedTimer m_duration;
  QScrollArea *m_scroll;
  QVBoxLayout *m_body;
  DeviceMap *m_map;
  QWidget *m_diagram;
  QWidget *m_quick;
  QStackedWidget *m_clipboardAction;
  QWidget *m_clientRetry;
  QWidget *m_connectionLink;
  QWidget *m_connection;
  QLabel *m_advice;
  PreferencePages *m_preferences;
  UpdatePage *m_updates;
};
