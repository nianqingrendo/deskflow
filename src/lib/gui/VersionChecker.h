/*
 * Deskflow 自维护版的更新检测与安装包暂存接口。
 * SPDX-FileCopyrightText: (C) 2012 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <memory>

#include <QCryptographicHash>
#include <QFile>
#include <QObject>
#include <QTemporaryDir>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

// 异步检查正式版本和暂存安装包。失败时不修改当前程序，错误通过日志报告。
class VersionChecker : public QObject
{
  Q_OBJECT
public:
  // parent 管理检查器生命周期。以下接口不抛出业务异常。
  explicit VersionChecker(QObject *parent = nullptr);
  enum class Phase { Idle, Checking, NoNewerVersion, Available, Downloading, Ready, Failed };
  Phase phase() const { return m_phase; }
  QString availableVersion() const { return m_release.version; }

  // 用户启用检查时发起一次请求，重复调用不会并发下载。
  void checkLatest();

  // 仅在暂存包的长度和 SHA-256 校验通过后提供安装参数，签名由 Mac 安装器核验。
  QString stagedUpdatePath() const { return m_stagedPath; }
  QString stagedUpdateVersion() const { return m_stagedPath.isEmpty() ? QString{} : m_release.version; }
  QString stagedUpdateSignature() const { return m_stagedPath.isEmpty() ? QString{} : m_release.signature; }
  QByteArray stagedUpdateSha256() const { return m_stagedPath.isEmpty() ? QByteArray{} : m_release.sha256; }

  // 仅在退出安装器启动成功后转交暂存目录清理责任，未交接的文件自动删除。
  void handOff() const;

Q_SIGNALS:
  void phaseChanged();
  void updateFound(const QString &version);
  void updateReady(const QString &version, const QString &path);

private:
  friend class VersionCheckerTests;

  // 正式版发布信息。仅通知的平台没有下载地址。
  struct Release
  {
    bool hasNoNewerVersion = false;
    QString version;
    QString signature;
    QUrl url;
    QByteArray sha256;
    qint64 size = 0;
  };

  // 从 json 中提取比 current 更新的正式版和指定 asset 的元数据，无效时返回空记录。
  static Release parseRelease(const QByteArray &json, const QString &current, const QString &asset);
  // 只接受 GitHub 发布文件的 HTTPS 分发地址。
  static bool isAssetRedirect(const QUrl &url);

  // 分别启动检查和下载请求，按上限接收数据，失败时丢弃本次响应。
  void request(const QUrl &url);
  void setPhase(Phase phase);
  bool appendData(int status, const QByteArray &data);
  void replyFinished(QNetworkReply *reply);

  // 在私有目录中创建新文件，写入成功且长度与摘要一致时才移交路径。
  bool openPackage();
  bool finishPackage();

  QNetworkAccessManager *m_network = nullptr;
  bool m_busy = false;
  Phase m_phase = Phase::Idle;
  QByteArray m_metadata;
  Release m_release;
  std::unique_ptr<QTemporaryDir> m_directory;
  QFile m_file;
  QCryptographicHash m_hash{QCryptographicHash::Sha256};
  QString m_stagedPath;
};
