/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "gui/desktop/DeviceMap.h"

class ServerConfig;

namespace DeviceTopology {
QList<DeviceMap::Node> nodes(const ServerConfig &config, const QStringList &onlineClients, bool isConnected);
}
