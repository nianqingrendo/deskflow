/*
 * 解析共享文件夹地址并检查本机可用的目录，不保存登录凭据。
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>

namespace deskflow::gui::sharing {

inline const QString kFolderKey = QStringLiteral("sharing/folder");

// 按 macOS 或 Windows 的路径规则解析输入。无效时返回空地址，无显式异常。
inline QUrl folderUrl(QString path, bool macOS)
{
  if (path.contains(QChar::Null))
    return {};

  if (!macOS) {
    path.replace('\\', '/');
    // 仅允许带盘符的绝对路径或含共享名的 UNC 路径，排除设备路径。
    static const QRegularExpression absolutePath(
        QStringLiteral(R"(\A(?:[A-Za-z]:/|//(?!\.\.?/)[^/@:?\s]+/[^/]+))")
    );
    return absolutePath.match(path).hasMatch() ? QUrl::fromLocalFile(path) : QUrl{};
  }

  if (path.startsWith('/') && !path.startsWith("//"))
    return QUrl::fromLocalFile(path);

  // 允许直接粘贴含空格的共享名，仍按严格模式检查地址其余部分。
  const QUrl url(path.replace(' ', QStringLiteral("%20")), QUrl::StrictMode);
  if (!url.isValid() || url.scheme() != QStringLiteral("smb") || url.host().isEmpty() || url.authority().contains('@') ||
      url.hasQuery() || url.hasFragment() || url.path().section('/', 1, 1).isEmpty())
    return {};
  return url;
}

// 验证解析结果，仅对文件路径检查目录是否可用。不可访问时返回 false，无显式异常。
inline bool isFolder(const QUrl &url)
{
  return url.isValid() && (url.scheme() == QStringLiteral("smb") ||
                           (url.isLocalFile() && QFileInfo(url.toLocalFile()).isDir()));
}

} // namespace deskflow::gui::sharing
