/*
 * Deskflow 配置加载、旧版迁移和客户端默认键位选择。
 * SPDX-FileCopyrightText: (C) 2025 - 2026 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "Settings.h"

#include "LogLevel.h"
#include "NetworkProtocol.h"
#include "UrlConstants.h"
#include "common/KeyboardModifier.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileSystemWatcher>
#include <QRect>
#include <QRegularExpression>
#include <QStandardPaths>

Settings *Settings::instance()
{
  static Settings m;
  return &m;
}

void Settings::setSettingsFile(const QString &settingsFile)
{
  if (Settings::settingsFile() == settingsFile) {
    qDebug("settings file already set, skipping");
    return;
  }

  if (instance()->m_settings)
    instance()->m_settings->deleteLater();

  instance()->m_settingsWatcher->removePath(instance()->m_settings->fileName());
  instance()->m_settings = new QSettings(settingsFile, QSettings::IniFormat, instance());
  instance()->m_settingsWatcher->addPath(settingsFile);
  instance()->m_settingsProxy->load(settingsFile);
  qInfo().noquote() << "settings file changed:" << instance()->m_settings->fileName();

  instance()->upgradeSettings();
  instance()->cleanSettings();
  instance()->cleanStateSettings();
  instance()->setupComputerName();
  instance()->checkIfSettingsWritableChange();
}

void Settings::setStateFile(const QString &stateFile)
{
  if (instance()->m_stateSettings->fileName() == stateFile) {
    qDebug("state file already set, skipping");
    return;
  }

  if (instance()->m_stateSettings)
    instance()->m_stateSettings->deleteLater();

  instance()->m_stateSettings = new QSettings(stateFile, QSettings::IniFormat, instance());
  qInfo().noquote() << "state file changed:" << instance()->m_stateSettings->fileName();
}

void Settings::clearState()
{
  instance()->m_stateSettings->clear();
  instance()->m_stateSettings->sync();
}

Settings::Settings(QObject *parent) : QObject(parent), m_settingsWatcher{new QFileSystemWatcher(this)}
{
  QString fileToLoad;
#ifdef Q_OS_WIN
  const auto portableFile = portableSettingsFile();
  qDebug().noquote() << "checking for portable settings file at:" << portableFile;
  if (QFile(portableFile).exists())
    fileToLoad = portableFile;
#else
  if (const auto xdgConfigHome = qEnvironmentVariable("XDG_CONFIG_HOME"); !xdgConfigHome.isEmpty())
    fileToLoad = QStringLiteral("%1/%2/%2.conf").arg(xdgConfigHome, kAppName);
#endif
  else if (QFile(UserSettingFile).exists())
    fileToLoad = UserSettingFile;
  else if (QFile(SystemSettingFile).exists())
    fileToLoad = SystemSettingFile;
  else
    fileToLoad = UserSettingFile;

  m_settings = new QSettings(fileToLoad, QSettings::IniFormat, this);
  m_settingsWritable = m_settings->isWritable();
  m_settingsWatcher->addPath(m_settings->fileName());
  connect(m_settingsWatcher, &QFileSystemWatcher::fileChanged, this, &Settings::checkIfSettingsWritableChange);
  m_settingsProxy = std::make_shared<QSettingsProxy>();
  m_settingsProxy->load(fileToLoad);
  qInfo().noquote() << "initial settings file:" << m_settings->fileName();

  const auto xdgStateHome = qEnvironmentVariable("XDG_STATE_HOME");
  const auto stateBase = !xdgStateHome.isEmpty()
                             ? xdgStateHome
                             : QStandardPaths::standardLocations(QStandardPaths::GenericStateLocation).at(0);
  const auto stateFile = QStringLiteral("%1/%2.state").arg(stateBase, kAppName);

  m_stateSettings = new QSettings(stateFile, QSettings::IniFormat, this);

  upgradeSettings();
  cleanSettings();
  cleanStateSettings();
  setupComputerName();
}

void Settings::upgradeSettings()
{
  if (const auto logValue = m_settings->value(Settings::Log::Level).toString();
      !LogLevel::logLevelOptions().contains(logValue, Qt::CaseInsensitive))
    m_settings->setValue(Settings::Log::Level, defaultValue(Settings::Log::Level));
  // 只转换旧组名前缀，保留新版已有的设置和设备名中的 screen_。
  const auto legacyPrefix = QStringLiteral("screen_");
  const auto keys = m_settings->allKeys();
  for (const auto &key : keys) {
    if (!key.startsWith(legacyPrefix))
      continue;
    const auto newKey = QStringLiteral("computer_") + key.sliced(legacyPrefix.size());
    if (!m_settings->contains(newKey))
      m_settings->setValue(newKey, m_settings->value(key));
  }
  for (const auto [oldKey, newKey] : m_upgradedMap.asKeyValueRange()) {
    if (m_settings->contains(newKey) || !m_settings->contains(oldKey))
      continue;
    if (oldKey == InternalConfig::Protocol) {
      m_settings->setValue(newKey, networkProtocolToOption(NetworkProtocol(m_settings->value(oldKey).toInt())));
    } else if (oldKey == InternalConfig::ClipboardSharingSize) {
      m_settings->setValue(newKey, m_settings->value(oldKey).toUInt() / 1024);
    } else {
      m_settings->setValue(newKey, m_settings->value(oldKey));
    }
  }

  // 旧版网格与新版设备配置共用同一文件。先按零基索引读取，再从根组补齐缺失的键。
  const QStringList fixKeys{
      Computer::HalfDuplexCapsLock, Computer::HalfDuplexNumLock, Computer::HalfDuplexScrollLock,
      Computer::XtestIsXineramaUnaware
  };
  const QStringList cornerKeys{
      Computer::SwitchCornerTopLeft, Computer::SwitchCornerTopRight, Computer::SwitchCornerBottomLeft,
      Computer::SwitchCornerBottomRight
  };
  const auto &modifierKeys = Computer::ModifierKeys;
  // 固定 1.26 的目标值顺序。最后一项表示禁用映射，不能当作 1.27 的 AltGr 来源。
  const QStringList modifierTargets{
      kModifierNameShift, kModifierNameCtrl, kModifierNameAlt, kModifierNameMeta, kModifierNameSuper, kModifierNameNone
  };
  QVariantMap pending;
  const int screenCount = m_settings->beginReadArray("internalConfig/screens");
  for (int i = 0; i < screenCount; ++i) {
    m_settings->setArrayIndex(i);
    const auto name = m_settings->value("name").toString();
    if (name.isEmpty())
      continue;

    pending.insert(Computer::Name.arg(name), name);
    pending.insert(Computer::SwitchCornerSize.arg(name), m_settings->value("switchCornerSize").toInt());

    // 按旧数组字段和目标键顺序复制布尔选项。缺项沿用默认值，无返回值或显式异常。
    const auto readFlags = [&](const QString &field, const QStringList &destinations) -> void {
      const int count = m_settings->beginReadArray(field + "Array");
      for (int j = 0; j < count && j < destinations.size(); ++j) {
        m_settings->setArrayIndex(j);
        pending.insert(destinations.at(j).arg(name), m_settings->value(field).toBool());
      }
      m_settings->endArray();
    };
    readFlags("fix", fixKeys);
    readFlags("switchCorner", cornerKeys);

    const int modifierCount = m_settings->beginReadArray("modifierArray");
    for (int j = 0; j < modifierCount && j < static_cast<int>(KeyboardModifier::AltGr); ++j) {
      m_settings->setArrayIndex(j);
      bool ok = false;
      const int target = m_settings->value("modifier").toInt(&ok);
      if (ok && target >= 0 && target < modifierTargets.size())
        pending.insert(modifierKeys.at(j).arg(name), modifierTargets.at(target));
    }
    m_settings->endArray();

    QStringList aliases;
    const int aliasCount = m_settings->beginReadArray("aliasArray");
    for (int j = 0; j < aliasCount; ++j) {
      m_settings->setArrayIndex(j);
      aliases.append(m_settings->value("alias").toString());
    }
    m_settings->endArray();
    aliases.removeDuplicates();
    pending.insert(Computer::Aliases.arg(name), aliases);
  }
  m_settings->endArray();

  for (const auto [key, value] : pending.asKeyValueRange()) {
    if (!m_settings->contains(key))
      m_settings->setValue(key, value);
  }
}

void Settings::cleanSettings()
{
  const QStringList keys = m_settings->allKeys();
  for (const QString &key : keys) {
    if (m_oldServerConfigKeys.contains(key) || key.startsWith("screen_"))
      m_settings->remove(key);
    if (key.startsWith(QStringLiteral("internalConfig")))
      continue;
    if (const auto group = key.mid(0, key.indexOf('/')); !m_validKeys.contains(key) && m_validGroup.contains(group))
      m_settings->remove(key);
    if (!m_settings->value(key).isValid())
      m_settings->remove(key);
  }
}

void Settings::cleanStateSettings()
{
  const QStringList keys = m_stateKeys;
  for (const QString &key : keys) {
    if (!m_stateKeys.contains(key))
      m_stateSettings->remove(key);
    if (m_stateSettings->value(key).toString().isEmpty() && !m_stateSettings->value(key).toRect().isValid())
      m_stateSettings->remove(key);
  }
}

void Settings::setupComputerName()
{
  if (m_settings->value(Settings::Core::ComputerName).toString().isEmpty())
    m_settings->setValue(Settings::Core::ComputerName, cleanComputerName(QSysInfo::machineHostName()));
}

QString Settings::cleanComputerName(const QString &name)
{
  static const auto hyphen = QStringLiteral("-");
  static const auto space = QStringLiteral(" ");
  static const auto underscore = QStringLiteral("_");
  static const auto period = QStringLiteral(".");
  static const auto nameRegex = QRegularExpression(QStringLiteral("[^\\w\\-\\.]"));

  QString cleanName = name.simplified();
  cleanName.replace(space, underscore);
  cleanName.replace(nameRegex, {});
  while (cleanName.startsWith(hyphen) || cleanName.startsWith(underscore) || cleanName.startsWith(period))
    cleanName.removeFirst();
  while (cleanName.endsWith(hyphen) || cleanName.endsWith(underscore) || cleanName.endsWith(period))
    cleanName.removeLast();
  if (cleanName.length() > 255) {
    cleanName.truncate(255);
    cleanName = cleanComputerName(cleanName);
  }
  return cleanName;
}

void Settings::checkIfSettingsWritableChange()
{
  if (!instance()->m_settingsWatcher->files().contains(Settings::settingsFile()))
    m_settingsWatcher->addPath(Settings::settingsFile());

  bool writable = Settings::isWritable();
  if (writable == m_settingsWritable)
    return;
  qDebug() << QString("Setting are now %1").arg(writable ? "writable" : "readonly");
  instance()->m_settingsWritable = writable;
  Q_EMIT instance()->settingsWritableChanged(writable);
}

QVariant Settings::defaultValue(const QString &key)
{
  if (key.startsWith(QStringLiteral("computer_"))) {
    const auto computerKey = key.mid(key.indexOf('/') + 1);
    return computerDefaults(computerKey);
  }

  if (m_defaultFalseValues.contains(key))
    return false;

  if (m_defaultTrueValues.contains(key))
    return true;

  if (key == Security::Certificate)
    return QStringLiteral("%1/%2.pem").arg(Settings::tlsDir(), kAppId);

  if (key == Security::KeySize)
    return 2048;

  if (key == Log::File)
    return QStringLiteral("%1/%2.log").arg(QDir::homePath(), kAppId);

  if (key == Log::Level)
    return QVariant::fromValue(LogLevel::Level::Info).toString();

  if (key == Daemon::Elevate)
    return !Settings::isPortableMode();

  if (key == Gui::UpdateCheckUrl)
    return kUrlUpdateCheck;

  if (key == Server::ExternalConfigFile)
    return QStringLiteral("%1/%2-server.conf").arg(Settings::settingsPath(), kAppId);

  if (key == Core::Port)
    return 24800;

  if (key == Core::ProcessMode) {
#ifdef Q_OS_WIN
    if (!Settings::isPortableMode())
      return Settings::ProcessMode::Service;
#endif
    return Settings::ProcessMode::Desktop;
  }

  if (key == Daemon::LogFile)
    return QStringLiteral("%1/%2-daemon.log").arg(Settings::settingsPath(), kAppId);

  if (key == Client::YScrollScale || key == Client::XScrollScale)
    return 1.0;

  if (key == Server::Protocol)
    return networkProtocolToOption(NetworkProtocol::Barrier);

  if (key == Server::GridWidth)
    return kServerGridWidth;

  if (key == Server::GridHeight)
    return kServerGridHeight;

  if (key == Server::Heartbeat)
    return 5000;

  if (key == Server::SwitchDelay || key == Server::SwitchDoubleTap)
    return 250;

  if (key == Server::ClipboardSize)
    return 3; // 3 MiB

  return QVariant();
}

QSettingsProxy &Settings::proxy()
{
  return *instance()->m_settingsProxy;
}

NetworkProtocol Settings::networkProtocol()
{
  return networkProtocolFromString(Settings::value(Server::Protocol).toString());
}

void Settings::save(bool emitSaving)
{
  if (!Settings::isWritable())
    qWarning().noquote() << "settings not saved, file is read-only:" << Settings::settingsFile();
  if (emitSaving)
    Q_EMIT instance()->serverSettingsChanged();
  instance()->m_settings->sync();
  instance()->m_stateSettings->sync();
}

QStringList Settings::validKeys()
{
  return Settings::m_validKeys;
}

QString Settings::serverConfigFile()
{
  bool useExt = value(Server::ExternalConfig).toBool();
  return useExt ? value(Server::ExternalConfigFile).toString() : defaultValue(Server::ExternalConfigFile).toString();
}

bool Settings::isServerConfigFileReadable()
{
  auto file = QFile(serverConfigFile());
  return file.open(QFile::ReadOnly);
}

bool Settings::isWritable()
{
  return instance()->m_settings->isWritable();
}

bool Settings::isPortableMode()
{
  // Enable portable mode only if the portable settings file exists in the expected location.
  return QFile(portableSettingsFile()).exists();
}

QString Settings::settingsFile()
{
  return QFileInfo(instance()->m_settings->fileName()).absoluteFilePath();
}

QString Settings::settingsPath()
{
#ifdef Q_OS_WIN
  if (!isPortableMode())
    return SystemDir;
#endif

  return QFileInfo(instance()->m_settings->fileName()).absolutePath();
}

QString Settings::tlsDir()
{
  return QStringLiteral("%1/tls").arg(instance()->settingsPath());
}

QString Settings::tlsTrustedServersDb()
{
  return QFileInfo(QStringLiteral("%1/trusted-servers").arg(instance()->tlsDir())).absoluteFilePath();
}

QString Settings::tlsTrustedClientsDb()
{
  return QFileInfo(QStringLiteral("%1/trusted-clients").arg(instance()->tlsDir())).absoluteFilePath();
}

QString Settings::logLevelText()
{
  return Settings::value(Log::Level).toString();
}

void Settings::setValue(const QString &key, const QVariant &value)
{
  const bool useState = Settings::m_stateKeys.contains(key) && !instance()->isPortableMode();
  auto settings = useState ? instance()->m_stateSettings : instance()->m_settings;

  if (settings->value(key) == value)
    return;

  if (!value.isValid())
    settings->remove(key);
  else {
    if (key == Settings::Core::ComputerName)
      settings->setValue(key, cleanComputerName(value.toString()));
    else
      settings->setValue(key, value);
  }

  settings->sync();
  Q_EMIT instance()->settingsChanged(key);
}

QVariant Settings::value(const QString &key)
{
  const bool useState = Settings::m_stateKeys.contains(key) && !instance()->isPortableMode();
  auto settings = useState ? instance()->m_stateSettings : instance()->m_settings;
  return settings->value(key, defaultValue(key));
}

void Settings::restoreDefaultSettings()
{
  for (const auto &key : m_validKeys) {
    instance()->setValue(key, defaultValue(key));
  }
}

QString Settings::portableSettingsFile()
{
  static const auto filename =
      QStringLiteral("%1/settings/%2.conf").arg(QCoreApplication::applicationDirPath(), kAppName);
  return QFileInfo(filename).absoluteFilePath();
}

void Settings::removeUnknownComputers(const QStringList &knownComputers)
{
  const QStringList knownGroups = instance()->m_settings->childGroups();
  for (const auto &group : knownGroups) {
    if (m_validGroup.contains(group) || knownComputers.contains(group))
      continue;
    instance()->m_settings->remove(group);
  }
}

QVariant Settings::computerDefaults(const QString &key)
{
  if (key.contains(QStringLiteral("halfDuplex")) || key.contains("xtestIsXineramaUnaware") || key.contains("X11") ||
      key.contains("Left") || key.contains("Right"))
    return false;
  if (key.endsWith("switchCornerSize"))
    return 0;
  if (key == "modifierAlt")
    return keyboardModifierToOption(KeyboardModifier::Alt);
  if (key == "modifierAltGr")
    return keyboardModifierToOption(KeyboardModifier::AltGr);
  if (key == "modifierCtrl")
    return keyboardModifierToOption(KeyboardModifier::Ctrl);
  if (key == "modifierMeta")
    return keyboardModifierToOption(KeyboardModifier::Meta);
  if (key == "modifierShift")
    return keyboardModifierToOption(KeyboardModifier::Shift);
  if (key == "modifierSuper")
    return keyboardModifierToOption(KeyboardModifier::Super);
  return QVariant();
}

bool Settings::isMacClient(const QString &name)
{
#ifdef Q_OS_WIN
  // 握手前的预览与旧客户端只识别完整设备名片段，排除 machine 等相似名称。
  static const QRegularExpression macName(
      QStringLiteral(R"((?:^|[-_.])(?:mac(?:mini|book(?:air|pro)?|pro|studio|os)?|imac)\d*(?:$|[-_.]))"),
      QRegularExpression::CaseInsensitiveOption
  );
  return macName.match(name).hasMatch() &&
         name.compare(value(Core::ComputerName).toString(), Qt::CaseInsensitive) != 0;
#else
  Q_UNUSED(name)
  return false;
#endif
}

/// 新设备或有自动标记的设备可按握手选键。任一显式映射均优先。参数为设备名，返回自动状态，未显式抛异常。
bool Settings::usesAutomaticModifiers(const QString &name)
{
  const auto *settings = instance()->m_settings;
  if (name.isEmpty() || name.compare(value(Core::ComputerName).toString(), Qt::CaseInsensitive) == 0)
    return false;
  if (!settings->value(Computer::AutomaticModifiers.arg(name), !settings->contains(Computer::Name.arg(name))).toBool())
    return false;
  for (const auto &key : Computer::ModifierKeys) {
    if (settings->contains(key.arg(name)))
      return false;
  }
  return true;
}

QList<int> Settings::macModifiers()
{
  using enum KeyboardModifier;
  static const QList<int> preset{
      static_cast<int>(Shift), static_cast<int>(Super), static_cast<int>(Alt),
      static_cast<int>(Meta), static_cast<int>(Ctrl), static_cast<int>(Alt)
  };
  return preset;
}

QList<int> Settings::computerModifiers(const QString &name)
{
  const auto defaults = isMacClient(name) ? macModifiers() : QList<int>{};
  QList<int> result;
  result.reserve(Computer::ModifierKeys.size());
  for (const auto &key : Computer::ModifierKeys) {
    const int index = static_cast<int>(result.size());
    const auto saved = name.isEmpty() ? QString{} : instance()->m_settings->value(key.arg(name)).toString();
    const auto target = saved.isEmpty() ? KeyboardModifier::DefaultMod : keyboardModifierFromString(saved);
    result.append(target == KeyboardModifier::DefaultMod ? defaults.value(index, index) : static_cast<int>(target));
  }
  return result;
}

QStringList Settings::knownComputers()
{
  const QStringList knownGroups = instance()->m_settings->childGroups();
  QStringList computers;
  for (const auto &group : knownGroups) {
    if (group.startsWith("computer_")) {
      computers.append(Settings::value(QStringLiteral("%1/name").arg(group)).toString());
    }
  }
  return computers;
}
