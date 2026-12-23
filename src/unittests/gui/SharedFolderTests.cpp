/*
 * 测试共享目录校验，不连接网络、不改本机设置。
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTest>

#include "gui/SharedFolder.h"

using namespace deskflow::gui::sharing;

// 验证两端路径及本地目录，测试均无参数、返回值和显式异常。
class SharedFolderTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  // Windows 允许绝对路径和完整 UNC，拒绝设备路径、凭据及网址。
  void windowsAllowsDriveAndUncFoldersOnly()
  {
    QVERIFY(folderUrl(QStringLiteral("C:/"), false).isLocalFile());
    const QUrl unc = folderUrl(QStringLiteral(R"(\\example.invalid\共享 文件)"), false);
    QCOMPARE(unc.host(), QStringLiteral("example.invalid"));
    QCOMPARE(unc.path(), QStringLiteral("/共享 文件"));
    QVERIFY(!folderUrl(QStringLiteral("C:relative"), false).isValid());
    QVERIFY(!folderUrl(QStringLiteral("//example.invalid/"), false).isValid());
    QVERIFY(!folderUrl(QStringLiteral("//user@example.invalid/share"), false).isValid());
    QVERIFY(!folderUrl(QStringLiteral(R"(\\.\device)"), false).isValid());
    QVERIFY(!folderUrl(QStringLiteral(R"(\\?\C:\)"), false).isValid());
    QVERIFY(!folderUrl(QStringLiteral("smb://example.invalid/share"), false).isValid());
  }

  // macOS 可打开已挂载目录和带转义空格的 SMB 共享。
  void macAllowsMountAndSmbShare()
  {
    QVERIFY(folderUrl(QStringLiteral("/Volumes/共享 文件"), true).isLocalFile());
    const QUrl smb = folderUrl(QStringLiteral("smb://example.invalid/shared%20folder"), true);
    QVERIFY(isFolder(smb));
    QCOMPARE(smb.path(), QStringLiteral("/shared folder"));
    QCOMPARE(folderUrl(QStringLiteral("smb://example.invalid/shared folder"), true), smb);
  }

  // 拒绝用户名、密码、参数、片段、缺失共享名和其他协议。
  void macRejectsCredentialsAndInvalidUrls()
  {
    for (const auto &path : {"", "relative", "//example.invalid/share", "smb://example.invalid/",
                             "smb:///share", "smb://user@example.invalid/share", "smb://user:pass@example.invalid/share",
                             "smb://example.invalid/share?user=x", "smb://example.invalid/share#x",
                             "file:///folder", "https://example.invalid/share"}) {
      QVERIFY2(!folderUrl(QString::fromLatin1(path), true).isValid(), path);
    }
  }

  // 本机只交给文件管理器打开现有目录，不打开普通文件和失效路径。
  void localFolderRejectsFilesAndMissingPaths()
  {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(isFolder(QUrl::fromLocalFile(directory.path())));
    QTemporaryFile file(directory.filePath(QStringLiteral("file-XXXXXX")));
    QVERIFY(file.open());
    QVERIFY(!isFolder(QUrl::fromLocalFile(file.fileName())));
    QVERIFY(!isFolder(QUrl::fromLocalFile(directory.filePath(QStringLiteral("missing")))));
    QVERIFY(!isFolder({}));
  }
};

QTEST_APPLESS_MAIN(SharedFolderTests)
#include "SharedFolderTests.moc"
