/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "UpdatePage.h"
#include "DesktopUi.h"
#include "common/Settings.h"
#include "common/VersionInfo.h"
#include "gui/VersionChecker.h"

#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

using DesktopUi::text;
using Phase = VersionChecker::Phase;

UpdatePage::UpdatePage(VersionChecker &checker)
    : m_checker(checker), m_status(new QLabel), m_auto(DesktopUi::toggle(text("Automatic updates", "自动检查更新"))),
      m_check(new QPushButton)
{
  auto body = new QVBoxLayout(this);
  body->setContentsMargins(0, 0, 0, 0);
  body->setSpacing(16);
  auto card = new QFrame;
  card->setProperty("df", "plate");
  auto stack = new QVBoxLayout(card);
  stack->setSpacing(10);
  stack->setContentsMargins(20, 28, 20, 28);
  auto logo = new QLabel;
  logo->setPixmap(QIcon(":/desktop/icons/logo.svg").pixmap(72, 72));
  stack->addWidget(logo, 0, Qt::AlignHCenter);
  auto title = new QLabel("Deskflow");
  title->setProperty("df", "brand");
  stack->addWidget(title, 0, Qt::AlignHCenter);
  auto version = new QLabel(QString::fromUtf8(kDisplayVersion));
  version->setProperty("df", "secondary");
  stack->addWidget(version, 0, Qt::AlignHCenter);
  m_status->setObjectName("updateStatus");
  m_status->setWordWrap(true);
  m_status->setAlignment(Qt::AlignCenter);
  stack->addWidget(m_status);
  m_check->setProperty("df", "primary");
  m_check->setObjectName("checkForUpdates");
  stack->addWidget(m_check, 0, Qt::AlignHCenter);
  body->addWidget(card);
  auto rows = DesktopUi::group(body);
  m_auto->setObjectName("autoUpdate");
#ifdef Q_OS_WIN
  const auto schedule = text("Check at launch and daily. The x64 portable version installs on tray exit.",
                             "启动时和每天检查一次。x64 便携版下载完成后，从托盘退出即可安装。");
#else
  const auto schedule = text("Check at launch and daily. Supported packages install on quit.",
                             "启动时和每天检查一次，支持自动安装的版本将在退出时更新。");
#endif
  DesktopUi::row(rows, text("Automatic updates", "自动检查更新"), schedule, m_auto, "update");
  auto releases = new QPushButton(text("View releases", "查看发布记录"));
  releases->setProperty("df", "button");
  DesktopUi::row(rows, text("Version history", "版本记录"), "nianqingrendo / deskflow", releases);
  connect(releases, &QPushButton::clicked, this, &UpdatePage::releasesRequested);
  connect(m_check, &QPushButton::clicked, &checker, &VersionChecker::checkLatest);
  connect(&checker, &VersionChecker::phaseChanged, this, &UpdatePage::refresh);
  connect(m_auto, &QCheckBox::clicked, this, [this](bool isEnabled) {
    Settings::setValue(Settings::Gui::AutoUpdateCheck, isEnabled);
    Settings::save(false);
    refresh();
  });
  refresh();
}

QString UpdatePage::statusText() const
{
  if (!m_auto->isChecked())
    return text("Turn on automatic updates to check and download.", "开启自动检查后，才会检查和下载更新。");
  const auto version = m_checker.availableVersion();
  switch (m_checker.phase()) {
  case Phase::Checking:
    return text("Checking for updates…", "正在检查更新…");
  case Phase::NoNewerVersion:
    return text("No newer version found", "未发现更新版本");
  case Phase::Downloading:
    return text("Downloading %1…", "正在下载 %1…").arg(version);
  case Phase::Ready:
    return text("%1 downloaded. Quit Deskflow to install.", "%1 已下载，退出 Deskflow 后将尝试安装。").arg(version);
  case Phase::Available:
    return text("Version %1 is available", "发现新版本 %1").arg(version);
  case Phase::Failed:
    return text("Update failed. Check the log and try again.", "更新失败，请查看日志后重试。");
  case Phase::Idle:
    return text("No check performed this session", "本次启动后尚未检查");
  }
  return {};
}

void UpdatePage::refresh()
{
  const auto phase = m_checker.phase();
  m_auto->setChecked(Settings::value(Settings::Gui::AutoUpdateCheck).toBool());
  m_auto->setEnabled(Settings::isWritable());
  m_status->setText(statusText());
  m_check->setEnabled(m_auto->isChecked() && phase != Phase::Checking && phase != Phase::Downloading && phase != Phase::Ready);
  m_check->setText(phase == Phase::Failed ? text("Try again", "重试") : text("Check for updates", "检查更新"));
}
