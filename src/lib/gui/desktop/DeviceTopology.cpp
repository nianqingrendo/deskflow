/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "gui/desktop/DeviceTopology.h"

#include "common/Settings.h"
#include "gui/config/ServerConfig.h"
#include "gui/desktop/DesktopUi.h"

#include <QHash>

namespace {
using Node = DeviceMap::Node;

QString clientHostName(bool isConnected)
{
  const auto hosts = Settings::value(Settings::Client::RemoteHost).toString().split(',', Qt::SkipEmptyParts);
  QStringList candidates;
  for (const auto &host : hosts) {
    const auto name = host.trimmed();
    if (!name.isEmpty() && !candidates.contains(name, Qt::CaseInsensitive))
      candidates.append(name);
  }
  if (candidates.size() == 1)
    return candidates.first();
  // The IPC event doesn't identify which fallback address was selected.
  if (candidates.size() > 1)
    return DesktopUi::text("Host (%1 addresses)", "主控（%1 个候选地址）").arg(candidates.size());
  return isConnected ? DesktopUi::text("Host", "主控电脑") : QString();
}

class ServerNodes
{
public:
  explicit ServerNodes(const ServerConfig &config)
  {
    const auto localName = config.getServerName();
    const int columns = Settings::value(Settings::Server::GridWidth).toInt();
    if (!config.useExternalConfig() && columns > 0)
      readGrid(config.computers(), columns, localName);
    if (!m_index.contains(localName.toCaseFolded())) {
      const auto aliases = Settings::value(Settings::Computer::Aliases.arg(localName)).toStringList();
      append({localName, Node::kUnplaced, true, true, true}, aliases);
    }
  }

  QList<Node> withConnectedClients(const QStringList &onlineClients)
  {
    for (const auto &client : onlineClients) {
      const auto name = client.trimmed();
      if (name.isEmpty())
        continue;
      const auto index = m_index.value(name.toCaseFolded(), -1);
      if (index >= 0)
        m_nodes[index].isOnline = true;
      else
        append({name, Node::kUnplaced, false, false, true});
    }
    return m_nodes;
  }

private:
  void readGrid(const ComputerList &computers, int columns, const QString &localName)
  {
    for (int i = 0; i < computers.size(); ++i) {
      const auto &computer = computers.at(i);
      if (computer.isNull())
        continue;
      const bool isLocal = computer.isServer() || computer.name().compare(localName, Qt::CaseInsensitive) == 0 ||
                           computer.aliases().contains(localName, Qt::CaseInsensitive);
      const QPoint cell(i % columns, i / columns);
      append({computer.name(), cell, isLocal, isLocal, isLocal}, computer.aliases());
    }
  }

  void append(const Node &node, const QStringList &aliases = {})
  {
    const qsizetype index = m_nodes.size();
    m_nodes.append(node);
    m_index.insert(node.name.toCaseFolded(), index);
    for (const auto &alias : aliases) {
      const auto key = alias.trimmed().toCaseFolded();
      if (!key.isEmpty() && !m_index.contains(key))
        m_index.insert(key, index);
    }
  }

  QList<Node> m_nodes;
  QHash<QString, qsizetype> m_index;
};
} // namespace

QList<DeviceMap::Node> DeviceTopology::nodes(const ServerConfig &config, const QStringList &onlineClients, bool isConnected)
{
  const auto mode = Settings::value(Settings::Core::CoreMode).value<Settings::CoreMode>();
  if (mode == Settings::CoreMode::Server)
    return ServerNodes(config).withConnectedClients(isConnected ? onlineClients : QStringList());

  QList<Node> result;
  if (mode == Settings::CoreMode::Client) {
    const auto host = clientHostName(isConnected);
    if (!host.isEmpty())
      result.append({host, Node::kUnplaced, false, true, isConnected});
  }
  result.append({config.getServerName(), Node::kUnplaced, true, false, true});
  return result;
}
