/*
 * Deskflow 的站点、帮助和自维护版本发布地址。
 * SPDX-FileCopyrightText: (C) 2024 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QString>

// important: this is used for settings paths on some platforms,
// and must not be a url. qt automatically converts this to reverse domain
// notation (rdn), e.g. org.deskflow
const auto kOrgDomain = QStringLiteral("deskflow.org");

const auto kUrlSourceQuery = QStringLiteral("source=gui");
const auto kUrlApp = QStringLiteral("https://%1").arg(kOrgDomain);
const auto kUrlHelp = QStringLiteral("%1/help?%2").arg(kUrlApp, kUrlSourceQuery);
const auto kUrlReleases = QStringLiteral("https://github.com/nianqingrendo/deskflow/releases");
const auto kUrlWiki = QStringLiteral("%1/wiki?%2").arg(kUrlApp, kUrlSourceQuery);
const auto kMacUpdateFeed = QStringLiteral(
    "https://api.github.com/repos/nianqingrendo/deskflow/contents/latest.json?ref=mac-updates"
);
#if defined(Q_OS_MACOS)
const auto kUrlDownload = kUrlReleases + QStringLiteral("?q=df-mac-");
const auto kUrlUpdateCheck = kMacUpdateFeed;
#else
const auto kUrlDownload = kUrlReleases + QStringLiteral("/latest");
const auto kUrlUpdateCheck = QStringLiteral("https://api.github.com/repos/nianqingrendo/deskflow/releases/latest");
#endif

#if defined(Q_OS_LINUX)
const auto kUrlGnomeTrayFix = QStringLiteral("https://extensions.gnome.org/extension/615/appindicator-support/");
#endif
