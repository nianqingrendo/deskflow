/*
 * Deskflow 自维护版正式发布检查、分块下载与校验。
 * SPDX-FileCopyrightText: (C) 2012 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "VersionChecker.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVersionNumber>

#include "common/Settings.h"
#include "common/UrlConstants.h"
#include "common/VersionInfo.h"

namespace {
constexpr qint64 kMaxMetadata = 1024 * 1024;
constexpr qint64 kMaxPackage = 256 * 1024 * 1024;
constexpr qint64 kReadBuffer = 64 * 1024;
constexpr int kTimeoutMs = 30000;
constexpr int kHttpOk = 200;
constexpr int kHttpFound = 302;
constexpr int kVersionSegments = 4;
const auto kTagPrefix = QStringLiteral("df-");
const auto kMacTagPrefix = QStringLiteral("df-mac-");
const auto kMacAsset = QStringLiteral("Deskflow-mac-arm64-update.zip");

// 发布正文只允许一个独立的签名行。这里限定编码，安装时再用固定公钥验签。
QString macReleaseSignature(const QString &body)
{
  constexpr auto kMinDerSize = 8;
  constexpr auto kMaxDerSize = 72;
  if (body.count(QStringLiteral("deskflow-mac-signature"), Qt::CaseInsensitive) != 1)
    return {};

  static const QRegularExpression pattern(
      QStringLiteral(R"((?:\A|\n)<!-- deskflow-mac-signature-v1:([A-Za-z0-9+/]+={0,2}) -->(?=\r?\n|\z))")
  );
  const auto signature = pattern.match(body).captured(1);
  const auto encoded = signature.toLatin1();
  const auto der = QByteArray::fromBase64(encoded, QByteArray::AbortOnBase64DecodingErrors);
  if (der.size() < kMinDerSize || der.size() > kMaxDerSize || der.toBase64() != encoded)
    return {};
  return signature;
}

// 仅在可退出升级的平台返回固定文件名，安装版及其余平台只通知。
QString platformAsset()
{
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
  return Settings::isPortableMode() ? QStringLiteral("Deskflow-win-x64-update.zip") : QString{};
#elif defined(Q_OS_MACOS) && (defined(Q_PROCESSOR_ARM_64) || defined(Q_PROCESSOR_X86_64))
  return kMacAsset;
#else
  return {};
#endif
}
} // namespace

VersionChecker::VersionChecker(QObject *parent) : QObject(parent), m_network{new QNetworkAccessManager(this)}
{
}

VersionChecker::Release
VersionChecker::parseRelease(const QByteArray &json, const QString &current, const QString &asset)
{
  const auto root = QJsonDocument::fromJson(json).object();
  const auto tag = root.value("tag_name").toString();
  const auto &prefix = asset == kMacAsset ? kMacTagPrefix : kTagPrefix;
  if (root.value("draft").toBool(true) || root.value("prerelease").toBool(true) || !tag.startsWith(prefix))
    return {};

  const auto version = tag.mid(prefix.size());
  const auto latest = QVersionNumber::fromString(version);
  const auto local = QVersionNumber::fromString(current);
  if (latest.segmentCount() != kVersionSegments || latest.toString() != version ||
      local.segmentCount() != kVersionSegments || local.toString() != current)
    return {};

  Release result;
  if (latest <= local) {
    result.hasNoNewerVersion = true;
    return result;
  }
  result.version = version;
  if (asset.isEmpty())
    return result;

  if (asset == kMacAsset) {
    result.signature = macReleaseSignature(root.value("body").toString());
    if (result.signature.isEmpty())
      return result;
  }

  const auto expected = kUrlReleases + QStringLiteral("/download/") + tag + "/" + asset;
  static const QRegularExpression digestPattern(QStringLiteral(R"(\Asha256:([a-fA-F0-9]{64})\z)"));
  const auto assets = root.value("assets").toArray();
  for (const auto &item : assets) {
    const auto entry = item.toObject();
    if (entry.value("name").toString() != asset)
      continue;

    const auto digest = digestPattern.match(entry.value("digest").toString());
    const auto size = entry.value("size").toInteger();
    if (!result.url.isEmpty() || entry.value("state").toString() != "uploaded" ||
        entry.value("browser_download_url").toString() != expected || size <= 0 || size > kMaxPackage ||
        !digest.hasMatch())
      return {};

    result.url = QUrl(expected);
    result.size = size;
    result.sha256 = digest.captured(1).toLatin1().toLower();
  }
  return result.url.isEmpty() ? Release{} : result;
}

bool VersionChecker::isAssetRedirect(const QUrl &url)
{
  static const QRegularExpression path(QStringLiteral(R"(\A/github-production-release-asset/[0-9]+/[a-fA-F0-9-]+\z)"));
  return url.isValid() && url.scheme() == "https" && url.authority() == "release-assets.githubusercontent.com" &&
         !url.hasFragment() && path.match(url.path(QUrl::FullyEncoded)).hasMatch();
}

void VersionChecker::checkLatest()
{
  if (!m_busy && m_stagedPath.isEmpty() && Settings::value(Settings::Gui::AutoUpdateCheck).toBool())
    request(QUrl(kUrlUpdateCheck));
}

void VersionChecker::setPhase(Phase phase)
{
  m_phase = phase;
  Q_EMIT phaseChanged();
}

void VersionChecker::request(const QUrl &url)
{
  m_busy = true;
  setPhase(m_file.isOpen() ? Phase::Downloading : Phase::Checking);
  QNetworkRequest request(url);
  if (url == QUrl(kMacUpdateFeed))
    request.setRawHeader("Accept", "application/vnd.github.raw+json");
  request.setRawHeader("User-Agent", "Deskflow-Updater");
  request.setRawHeader("Accept-Encoding", "identity");
  request.setTransferTimeout(kTimeoutMs);
  request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
  request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
  request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
  request.setMaximumRedirectsAllowed(1);

  auto *reply = m_network->get(request);
  reply->setReadBufferSize(kReadBuffer);
  connect(reply, &QNetworkReply::redirected, this, [this, reply](const QUrl &target) {
    if (m_file.isOpen() && isAssetRedirect(target))
      reply->redirectAllowed();
    else
      reply->abort();
  });
  connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
    const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    while (reply->bytesAvailable() > 0) {
      const auto data = reply->read(kReadBuffer);
      if (data.isEmpty() || !appendData(status, data)) {
        reply->abort();
        return;
      }
    }
  });
  connect(reply, &QNetworkReply::finished, this, [this, reply]() { replyFinished(reply); });
}

bool VersionChecker::appendData(int status, const QByteArray &data)
{
  // GitHub 返回的 302 可能含有 HTML，只有最终 200 的正文能写入文件或参与摘要计算。
  if (status != kHttpOk)
    return status == kHttpFound && m_file.isOpen();

  if (m_file.isOpen()) {
    if (data.size() > m_release.size - m_file.pos() || m_file.write(data) != data.size())
      return false;
    m_hash.addData(data);
  } else {
    if (data.size() > kMaxMetadata - m_metadata.size())
      return false;
    m_metadata.append(data);
  }
  return true;
}

void VersionChecker::replyFinished(QNetworkReply *reply)
{
  reply->deleteLater();
  m_busy = false;
  const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  const bool success = reply->error() == QNetworkReply::NoError && status == kHttpOk &&
                       Settings::value(Settings::Gui::AutoUpdateCheck).toBool();
  if (m_file.isOpen()) {
    if (success && finishPackage()) {
      setPhase(Phase::Ready);
      Q_EMIT updateReady(m_release.version, m_stagedPath);
    } else {
      m_file.close();
      m_directory.reset();
      setPhase(Phase::Failed);
      qWarning("更新包下载或校验失败，保留当前版本。");
    }
    return;
  }

  m_release = success ? parseRelease(m_metadata, kVersion, platformAsset()) : Release{};
  m_metadata.clear();
  if (!success)
    qWarning("无法取得正式发布信息，HTTP 状态码 %d。", status);
  if (m_release.version.isEmpty()) {
    setPhase(m_release.hasNoNewerVersion ? Phase::NoNewerVersion : Phase::Failed);
    return;
  }

  if (m_release.url.isEmpty()) {
    setPhase(Phase::Available);
  } else if (openPackage()) {
    request(m_release.url);
  } else {
    setPhase(Phase::Failed);
    qWarning("无法创建更新包暂存文件，保留当前版本。");
  }
  Q_EMIT updateFound(m_release.version);
}

bool VersionChecker::openPackage()
{
  const auto base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
  if (base.isEmpty() || !QDir().mkpath(base))
    return false;

  m_directory = std::make_unique<QTemporaryDir>(QDir(base).filePath("update-XXXXXX"));
  if (!m_directory->isValid())
    return false;

  m_hash.reset();
  m_file.setFileName(m_directory->filePath(m_release.url.fileName()));
  return m_file.open(QIODevice::WriteOnly | QIODevice::NewOnly);
}

bool VersionChecker::finishPackage()
{
  if (!m_file.flush() || m_file.size() != m_release.size || m_hash.result().toHex() != m_release.sha256)
    return false;

  m_file.close();
  m_stagedPath = m_file.fileName();
  return true;
}

void VersionChecker::handOff() const
{
  if (!m_stagedPath.isEmpty())
    m_directory->setAutoRemove(false);
}
