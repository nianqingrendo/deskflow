/*
 * 在本地验证自维护版的发布信息、下载边界和暂存文件，不请求 GitHub。
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QStringList>
#include <QTest>

#include "common/UrlConstants.h"
#include "gui/VersionChecker.h"

namespace {
const auto kWindows = QStringLiteral("Deskflow-win-x64-update.zip");
const auto kMac = QStringLiteral("Deskflow-mac-arm64-update.zip");
const auto kCurrent = QStringLiteral("1.27.0.9");
const auto kVersion = QStringLiteral("1.27.0.10");
const auto kTag = QStringLiteral("df-1.27.0.10");
const auto kMacTag = QStringLiteral("df-mac-1.27.0.10");
const auto kSignature = QStringLiteral("MAYCAQECAQE=");
const auto kSignatureLine = QStringLiteral("<!-- deskflow-mac-signature-v1:") + kSignature + " -->";
const auto kDigest = QByteArrayLiteral("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
const auto kDownload = QStringLiteral("https://github.com/nianqingrendo/deskflow/releases/download/df-1.27.0.10/");
const auto kMacDownload = QStringLiteral("https://github.com/nianqingrendo/deskflow/releases/download/df-mac-1.27.0.10/");
constexpr auto kMetadataLimit = 1024 * 1024;
constexpr auto kPackageLimit = 256 * 1024 * 1024;
constexpr int kOk = 200;
constexpr int kRedirect = 302;
constexpr int kNotFound = 404;

// 根据文件名生成内容为 abc 的发布附件数据，不访问文件系统。
QJsonObject asset(const QString &name)
{
  return {
      {"name", name}, {"state", "uploaded"}, {"size", 3},
      {"digest", "sha256:" + QString::fromLatin1(kDigest)}, {"browser_download_url", (name == kMac ? kMacDownload : kDownload) + name}
  };
}

// 将给定的附件列表包装为正式发布 JSON。
QJsonObject release(const QJsonArray &assets, const QString &tag = kTag)
{
  return {{"tag_name", tag}, {"draft", false}, {"prerelease", false}, {"body", kSignatureLine}, {"assets", assets}};
}
} // namespace

// 各用例无参数和返回值，失败由 QtTest 报告，不抛出业务异常。
class VersionCheckerTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  // 所有暂存文件均使用测试目录。
  void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

  // 按数字比较四段版本，仅为对应平台选取附件。
  void acceptsHigherFourthSegmentAndMatchingPlatform()
  {
#if defined(Q_OS_MACOS)
    QCOMPARE(kUrlUpdateCheck, QStringLiteral("https://api.github.com/repos/nianqingrendo/deskflow/contents/latest.json?ref=mac-updates"));
#else
    QCOMPARE(kUrlUpdateCheck, QStringLiteral("https://api.github.com/repos/nianqingrendo/deskflow/releases/latest"));
#endif
    const auto json = QJsonDocument(release({asset(kWindows)})).toJson();
    const auto macJson = QJsonDocument(release({asset(kMac)}, kMacTag)).toJson();
    QVERIFY(VersionChecker::parseRelease(json, kCurrent, kMac).version.isEmpty());
    QVERIFY(VersionChecker::parseRelease(macJson, kCurrent, kWindows).version.isEmpty());
    for (const auto &name : {kWindows, kMac}) {
      const auto latest = VersionChecker::parseRelease(name == kMac ? macJson : json, kCurrent, name);
      QCOMPARE(latest.version, kVersion);
      QCOMPARE(latest.url, QUrl((name == kMac ? kMacDownload : kDownload) + name));
      QCOMPARE(latest.sha256, kDigest);
      QCOMPARE(latest.signature, name == kMac ? kSignature : QString{});
      QCOMPARE(latest.size, 3);
    }
    const auto notification = VersionChecker::parseRelease(json, kCurrent, {});
    QCOMPARE(notification.version, kVersion);
    QVERIFY(notification.url.isEmpty());
    QVERIFY(VersionChecker::parseRelease(json, kVersion, kWindows).version.isEmpty());
    QVERIFY(VersionChecker::parseRelease(json, "1.27.1.0", kWindows).version.isEmpty());
    QVERIFY(VersionChecker::parseRelease(json, "1.27.0", kWindows).version.isEmpty());
  }

  void acceptsMacSignatureWithUnixAndWindowsNewlines()
  {
    auto root = release({asset(kMac)}, kMacTag);
    for (const auto &newline : {QStringLiteral("\n"), QStringLiteral("\r\n")}) {
      root.insert("body", QStringLiteral("更新说明") + newline + kSignatureLine + newline + "结束");
      const auto latest = VersionChecker::parseRelease(QJsonDocument(root).toJson(), kCurrent, kMac);
      QCOMPARE(latest.signature, kSignature);
      QCOMPARE(latest.url, QUrl(kMacDownload + kMac));
    }
  }

  void onlyNotifiesMacForMissingAmbiguousOrNonCanonicalSignatures()
  {
    auto root = release({asset(kMac)}, kMacTag);
    const auto oversized = QString::fromLatin1(QByteArray(73, 'a').toBase64());
    const QStringList bodies = {
        {}, "unsigned", "prefix " + kSignatureLine, kSignatureLine + " suffix",
        kSignatureLine + "\n" + kSignatureLine, kSignatureLine + "\r\n" + kSignatureLine.toUpper(),
        kSignatureLine + "\n<!-- deskflow-mac-signature-v2:bad -->",
        "<!-- deskflow-mac-signature-v1:MAYCAQECAQF= -->",
        "<!-- deskflow-mac-signature-v1:MAYCAQECAQE -->",
        "<!-- deskflow-mac-signature-v1:MAYC AQECAQE= -->",
        "<!-- deskflow-mac-signature-v1:YWJj -->",
        "<!-- deskflow-mac-signature-v1:" + oversized + " -->"
    };
    for (const auto &body : bodies) {
      root.insert("body", body.isNull() ? QJsonValue(QJsonValue::Undefined) : QJsonValue(body));
      const auto json = QJsonDocument(root).toJson();
      const auto mac = VersionChecker::parseRelease(json, kCurrent, kMac);
      QCOMPARE(mac.version, kVersion);
      QVERIFY2(mac.url.isEmpty() && mac.signature.isEmpty(), qPrintable(body));
      QVERIFY(VersionChecker::parseRelease(json, kCurrent, kWindows).url.isEmpty());
    }
  }

  // 缺少状态、草稿、预发布和带后缀或越界的版本都不得触发通知。
  void rejectsMalformedOrUnstableReleases()
  {
    QVERIFY(VersionChecker::parseRelease("{", kCurrent, {}).version.isEmpty());
    for (const auto &flag : {"draft", "prerelease"}) {
      auto root = release({});
      root.remove(flag);
      QVERIFY(VersionChecker::parseRelease(QJsonDocument(root).toJson(), kCurrent, {}).version.isEmpty());
      root.insert(flag, true);
      QVERIFY(VersionChecker::parseRelease(QJsonDocument(root).toJson(), kCurrent, {}).version.isEmpty());
    }
    for (const auto &tag : {"v1.28.0.0", "df-1.28.0", "df-1.28.-1.0", "df-1.28.0.0-rc", "df-1.28.0.0.1",
                            "df-1.28.0.99999999999999999", "df-1.28.0.0\n"}) {
      auto root = release({});
      root.insert("tag_name", tag);
      QVERIFY2(VersionChecker::parseRelease(QJsonDocument(root).toJson(), kCurrent, {}).version.isEmpty(), tag);
    }
  }

  // 下载条目必须唯一，长度、摘要、上传状态和整个下载地址均受约束。
  void rejectsAmbiguousOrInvalidAssets()
  {
    const auto accepted = [](const QJsonArray &assets) {
      return !VersionChecker::parseRelease(QJsonDocument(release(assets)).toJson(), kCurrent, kWindows).url.isEmpty();
    };
    const auto valid = asset(kWindows);
    QVERIFY(!accepted({asset(kMac)}));
    QVERIFY(!accepted({valid, valid}));
    auto largest = valid;
    largest.insert("size", kPackageLimit);
    QVERIFY(accepted({largest}));
    const auto foreign = QStringLiteral("https://github.com/another/deskflow/releases/download/") +
                         kTag + "/" + kWindows;
    const QJsonArray invalid = {
        QJsonObject{{"size", 0}}, QJsonObject{{"size", -1}}, QJsonObject{{"size", 1.5}},
        QJsonObject{{"size", kPackageLimit + 1}}, QJsonObject{{"state", "new"}},
        QJsonObject{{"digest", QJsonValue::Null}}, QJsonObject{{"digest", "sha256:00"}},
        QJsonObject{{"digest", "sha256:" + QString(64, 'z')}},
        QJsonObject{{"browser_download_url", foreign}},
        QJsonObject{{"browser_download_url", kDownload + kWindows + "?extra"}},
        QJsonObject{{"browser_download_url", kDownload + kMac}}
    };
    for (const auto &item : invalid) {
      auto entry = valid;
      const auto change = item.toObject();
      entry.insert(change.begin().key(), change.begin().value());
      QVERIFY(!accepted({entry}));
    }
  }

  // 允许 GitHub 的 HTTPS 分发跳转，拒绝凭据、非标准端口、错误主机和路径。
  void restrictsDownloadRedirects()
  {
    const auto path = QStringLiteral("/github-production-release-asset/123/abcd-1234?token=test");
    QVERIFY(VersionChecker::isAssetRedirect(QUrl("https://release-assets.githubusercontent.com" + path)));
    for (const auto &host : {"http://release-assets.githubusercontent.com",
                             "https://release-assets.githubusercontent.com:8080",
                             "https://user@release-assets.githubusercontent.com",
                             "https://release-assets.githubusercontent.com.invalid", "https://github.com"}) {
      QVERIFY(!VersionChecker::isAssetRedirect(QUrl(host + path)));
    }
    QVERIFY(!VersionChecker::isAssetRedirect(QUrl("https://release-assets.githubusercontent.com/other")));
  }

  // 超限元数据与溢出分块不写入，短包和同长度错误内容不移交。
  void rejectsIncompleteOversizedAndCorruptData()
  {
    VersionChecker checker;
    QVERIFY(!checker.appendData(kRedirect, "redirect"));
    QVERIFY(checker.appendData(kOk, QByteArray(kMetadataLimit, 'x')));
    QVERIFY(!checker.appendData(kOk, "x"));
    const auto json = QJsonDocument(release({asset(kWindows)})).toJson();
    checker.m_release = VersionChecker::parseRelease(json, kCurrent, kWindows);
    QVERIFY(checker.openPackage());
    QVERIFY(!checker.appendData(kNotFound, "missing"));
    QVERIFY(!checker.appendData(kOk, "abcd"));
    QVERIFY(checker.appendData(kOk, "ab"));
    QVERIFY(!checker.finishPackage());
    QVERIFY(checker.appendData(kOk, "d"));
    QVERIFY(!checker.finishPackage());
    QVERIFY(checker.stagedUpdatePath().isEmpty());
    QVERIFY(checker.stagedUpdateVersion().isEmpty());
    QVERIFY(checker.stagedUpdateSha256().isEmpty());
  }

  // 分块写入后同时验证实际文件、版本、长度与独立的 SHA-256 样本。
  void stagesOnlyVerifiedPackage()
  {
    VersionChecker checker;
    checker.m_release = VersionChecker::parseRelease(QJsonDocument(release({asset(kMac)}, kMacTag)).toJson(), kCurrent, kMac);
    QVERIFY(checker.openPackage());
    QVERIFY(checker.appendData(kRedirect, "<html>redirect</html>"));
    QVERIFY(checker.appendData(kOk, "a"));
    QVERIFY(checker.appendData(kOk, "bc"));
    QVERIFY(checker.stagedUpdatePath().isEmpty());
    QVERIFY(checker.stagedUpdateSignature().isEmpty());
    QVERIFY(checker.finishPackage());
    QVERIFY(checker.m_directory->autoRemove());
    checker.handOff();
    QVERIFY(!checker.m_directory->autoRemove());
    checker.m_directory->setAutoRemove(true);
    QCOMPARE(checker.stagedUpdatePath(), checker.m_directory->filePath(kMac));
    QCOMPARE(checker.stagedUpdateVersion(), kVersion);
    QCOMPARE(checker.stagedUpdateSha256(), kDigest);
    QCOMPARE(checker.stagedUpdateSignature(), kSignature);
    QFile file(checker.stagedUpdatePath());
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArrayLiteral("abc"));
  }

  // 用户关闭更新或安装器未启动时，析构会删除已验证但未移交的暂存包。
  void removesUnclaimedPackageOnExit()
  {
    QString path;
    {
      VersionChecker checker;
      const auto json = QJsonDocument(release({asset(kWindows)})).toJson();
      checker.m_release = VersionChecker::parseRelease(json, kCurrent, kWindows);
      QVERIFY(checker.openPackage());
      QVERIFY(checker.appendData(kOk, "abc"));
      QVERIFY(checker.finishPackage());
      path = checker.stagedUpdatePath();
      QVERIFY(QFile::exists(path));
    }
    QVERIFY(!QFile::exists(path));
  }
};

QTEST_GUILESS_MAIN(VersionCheckerTests)
#include "VersionCheckerTests.moc"
