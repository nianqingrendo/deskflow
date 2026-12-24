/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "PreferencePages.h"

#include "common/Settings.h"
#include "gui/config/ServerConfig.h"
#include "gui/desktop/DesktopUi.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTextDocument>
#include <QVBoxLayout>

#include <array>

using DesktopUi::text;

namespace {
constexpr std::array kSourceKeys{KeyboardModifier::Ctrl, KeyboardModifier::Alt, KeyboardModifier::Super};
constexpr int kMaximumClipboardMiB = 10000;
constexpr int kDeviceValueWidth = 178;

QVBoxLayout *content(QWidget *parent)
{
  auto *layout = new QVBoxLayout(parent);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(12);
  return layout;
}

QWidget *panel(QVBoxLayout *outer)
{
  auto *widget = new QWidget;
  outer->addWidget(widget);
  return widget;
}

QPushButton *action(const QString &label, const char *style = "button")
{
  auto *button = new QPushButton(label);
  button->setProperty("df", style);
  button->setCursor(Qt::PointingHandCursor);
  return button;
}

QLabel *note(const QString &message = {})
{
  auto *label = new QLabel(message);
  label->setProperty("df", "secondary");
  label->setTextFormat(Qt::PlainText);
  label->setWordWrap(true);
  return label;
}

void setValueLabel(QPushButton *button, const QString &value)
{
  auto display = button->fontMetrics().elidedText(value, Qt::ElideMiddle, kDeviceValueWidth);
  button->setText(display.replace("&", "&&"));
  button->setToolTip(Qt::convertFromPlainText(value));
  button->setAccessibleDescription(value);
}

QString modifierTitle(int modifier, bool isMac)
{
  using enum KeyboardModifier;
  switch (static_cast<KeyboardModifier>(modifier)) {
  case Shift:
    return QStringLiteral("Shift");
  case Ctrl:
    return isMac ? QStringLiteral("Control ⌃") : QStringLiteral("Ctrl");
  case Alt:
    return isMac ? QStringLiteral("Option ⌥") : QStringLiteral("Alt");
  case Meta:
    return QStringLiteral("Meta");
  case Super:
    return isMac ? QStringLiteral("Command ⌘") : QStringLiteral("Super");
  case AltGr:
    return QStringLiteral("AltGr");
  case None:
    return text("None", "无");
  default:
    return text("Default", "默认");
  }
}

void selectOption(QComboBox *selector, int value, const QString &suffix)
{
  if (value > 0 && selector->findData(value) < 0)
    selector->addItem(QString::number(value) + suffix, value);
  selector->setCurrentIndex(selector->findData(value));
}

int currentDelay()
{
  if (!Settings::value(Settings::Server::EnableSwitchDelay).toBool())
    return 0;
  return Settings::value(Settings::Server::SwitchDelay).toInt();
}

void syncTargets(QComboBox *devices, const ServerConfig *config)
{
  const QSignalBlocker blocker(devices);
  if (!config) {
    devices->clear();
    return;
  }
  const auto selected = devices->currentText();
  int row = 0;
  for (const auto &computer : config->computers()) {
    if (computer.isServer() || computer.isNull())
      continue;
    const auto keys = QVariant::fromValue(computer.modifiers());
    if (row == devices->count()) {
      devices->addItem(computer.name(), keys);
    } else {
      if (devices->itemText(row) != computer.name())
        devices->setItemText(row, computer.name());
      if (devices->itemData(row) != keys)
        devices->setItemData(row, keys);
    }
    ++row;
  }
  while (devices->count() > row)
    devices->removeItem(row);
  devices->setCurrentText(selected);
}

QWidget *testPanel(bool isOutgoing)
{
  auto *box = new QFrame;
  box->setProperty("df", "plate");
  auto *layout = content(box);
  layout->setContentsMargins(16, 16, 16, 16);
  const auto label = isOutgoing ? text("Copy here", "在本机复制") : text("Paste here", "在本机粘贴");
  layout->addWidget(DesktopUi::heading(label));
  auto *editor = new QPlainTextEdit;
  editor->setObjectName(isOutgoing ? "outgoingText" : "incomingText");
  editor->setAccessibleName(label);
  editor->setTabChangesFocus(true);
  editor->setMinimumHeight(96);
  editor->setMaximumHeight(120);
  editor->setPlaceholderText(
      isOutgoing ? text("Type test text here", "输入普通测试文字")
                 : text("Paste text copied on another device", "在其他设备复制文字后，手动粘贴到这里")
  );
  layout->addWidget(editor);
  auto *button = action(isOutgoing ? text("Copy text", "复制文字") : text("Clear", "清空"));
  button->setObjectName(isOutgoing ? "copyTestText" : "clearTestText");
  button->setEnabled(false);
  layout->addWidget(button, 0, Qt::AlignRight);
  QObject::connect(editor, &QPlainTextEdit::textChanged, button, [editor, button] {
    button->setEnabled(!editor->document()->isEmpty());
  });
  QObject::connect(button, &QPushButton::clicked, editor, [editor, isOutgoing] {
    if (!isOutgoing) {
      editor->clear();
      return;
    }
    editor->selectAll();
    editor->copy();
    editor->setFocus();
  });
  return box;
}
} // namespace

PreferencePages::PreferencePages(QWidget *parent) : QWidget(parent)
{
  auto *pages = content(this);
  pages->addWidget(keyboardPage());
  pages->addWidget(clipboardPage());
  pages->addWidget(generalPage());
  selectPage(0);
  setThemeIndex(0);
  connect(Settings::instance(), &Settings::settingsWritableChanged, this, [this] { refresh(m_isServer); });
  refresh(Settings::value(Settings::Core::CoreMode).value<Settings::CoreMode>() == Settings::CoreMode::Server);
}

void PreferencePages::selectPage(int index)
{
  // Only the visible page should determine the scrollable height.
  for (int i = 0; i < layout()->count(); ++i)
    layout()->itemAt(i)->widget()->setVisible(i == index);
}

void PreferencePages::setServerConfig(const ServerConfig &config)
{
  m_config = &config;
  refreshMappings();
}

void PreferencePages::setThemeIndex(int index)
{
  DesktopUi::syncTheme(m_theme, index);
}

QCheckBox *PreferencePages::boundToggle(const QString &key, const QString &title)
{
  auto *toggle = DesktopUi::toggle(title);
  toggle->setObjectName(key);
  m_toggles.insert(key, toggle);
  connect(toggle, &QCheckBox::clicked, this, [this, key](bool isChecked) { saveToggle(key, isChecked); });
  return toggle;
}

QCheckBox *PreferencePages::quickToggle(const QString &key)
{
  auto *source = m_toggles.value(key);
  Q_ASSERT(source);
  auto *quick = DesktopUi::toggle(source->accessibleName());
  quick->setObjectName("quick-" + key);
  quick->setChecked(source->isChecked());
  quick->setEnabled(source->isEnabled());
  connect(quick, &QCheckBox::clicked, source, &QCheckBox::click);
  connect(source, &QCheckBox::toggled, quick, &QCheckBox::setChecked);
  connect(Settings::instance(), &Settings::settingsWritableChanged, quick, &QWidget::setEnabled);
  return quick;
}

QWidget *PreferencePages::keyboardPage()
{
  auto *page = new QWidget;
  auto *layout = content(page);
  addMappingRows(layout);
  layout->addSpacing(2);
  addMouseRows(layout);
  m_roleOptions = action({});
  connect(m_roleOptions, &QPushButton::clicked, this, [this] {
    if (m_isServer)
      Q_EMIT serverRequested();
    else
      Q_EMIT clientRequested();
  });
  layout->addWidget(m_roleOptions, 0, Qt::AlignRight);
  layout->addStretch();
  return page;
}

void PreferencePages::addMappingRows(QVBoxLayout *layout)
{
  auto *header = new QHBoxLayout;
  m_mappingHeading = DesktopUi::heading({});
  header->addWidget(m_mappingHeading, 1);
  m_devices = new QComboBox;
  m_devices->setObjectName("mappingTarget");
  m_devices->setAccessibleName(text("Target computer", "目标设备"));
  m_devices->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  m_devices->setMinimumContentsLength(12);
  m_devices->setMaximumWidth(216);
  connect(m_devices, &QComboBox::currentIndexChanged, this, &PreferencePages::showSelectedMapping);
  header->addWidget(m_devices);
  layout->addLayout(header);

  m_mappings = panel(layout);
  auto *rows = DesktopUi::group(content(m_mappings));
  const std::array titles{text("Ctrl", "Ctrl 键"), text("Alt", "Alt 键"), text("Windows / Super", "Windows 键 / Super")};
  const std::array subtitles{
      text("Copy, paste and undo", "复制、粘贴和撤销"), text("Keyboard shortcuts", "组合快捷键"),
      text("System shortcuts", "系统快捷键")
  };
  for (size_t index = 0; index < kSourceKeys.size(); ++index) {
    auto *value = new QLabel;
    value->setProperty("df", "label");
    value->setTextFormat(Qt::PlainText);
    m_targets.append(value);
    const auto symbol = kSourceKeys[index] == KeyboardModifier::Super ? "win" : "keyboard";
    DesktopUi::row(rows, titles[index], subtitles[index], value, symbol);
  }
  m_mappingNote = note();
  layout->addWidget(m_mappingNote);
}

void PreferencePages::addMouseRows(QVBoxLayout *layout)
{
  m_mouseHeading = DesktopUi::heading(text("Mouse and switching", "鼠标与切屏"));
  layout->addWidget(m_mouseHeading);
  m_clientMouse = panel(layout);
  auto *clientRows = DesktopUi::group(content(m_clientMouse));
  const auto vertical = text("Reverse vertical scrolling", "反转垂直滚动方向");
  const auto horizontal = text("Reverse horizontal scrolling", "反转水平滚动方向");
  DesktopUi::row(
      clientRows, vertical, text("For shared mouse input on this device", "仅影响本机收到的共享鼠标输入"),
      boundToggle(Settings::Client::InvertYScroll, vertical)
  );
  DesktopUi::row(
      clientRows, horizontal, text("Changing scroll direction restarts sharing", "修改滚动方向后，共享会短暂中断并重新连接"),
      boundToggle(Settings::Client::InvertXScroll, horizontal)
  );

  m_serverMouse = panel(layout);
  auto *serverRows = DesktopUi::group(content(m_serverMouse));
  const auto delay = text("Edge delay", "边缘停留时间");
  m_delay = new QComboBox;
  m_delay->setObjectName(Settings::Server::SwitchDelay);
  m_delay->setAccessibleName(delay);
  m_delay->addItem(text("No delay", "无延迟"), 0);
  for (const int ms : {100, 250, 500})
    m_delay->addItem(QString::number(ms) + text(" ms", " 毫秒"), ms);
  connect(m_delay, &QComboBox::activated, this, &PreferencePages::saveSwitchDelay);
  DesktopUi::row(serverRows, delay, text("Avoid switching by accident", "防止鼠标意外切屏"), m_delay);
  const auto doubleTap = text("Double tap the edge", "触碰两次边缘才切屏");
  DesktopUi::row(
      serverRows, doubleTap, text("Changing switching options restarts sharing", "修改切屏设置后，将重新启动共享"),
      boundToggle(Settings::Server::EnableSwitchDoubleTap, doubleTap)
  );
}

QWidget *PreferencePages::clipboardPage()
{
  auto *page = new QWidget;
  auto *layout = content(page);
  const auto sharing = text("Share clipboard", "共享剪贴板");
  m_sharing = panel(layout);
  auto *controls = DesktopUi::group(content(m_sharing));
  DesktopUi::row(
      controls, sharing, text("Copy and paste between connected computers", "允许已连接的设备双向复制粘贴"),
      boundToggle(Settings::Server::EnableClipboard, sharing), "clipboard"
  );
  const auto limit = text("Size limit", "单次大小上限");
  m_limit = new QComboBox;
  m_limit->setObjectName(Settings::Server::ClipboardSize);
  m_limit->setPlaceholderText("0 MiB");
  m_limit->setAccessibleName(limit);
  for (const int size : {1, 3, 5, 10, 20, 50, 100})
    m_limit->addItem(QString::number(size) + " MiB", size);
  connect(m_limit, &QComboBox::activated, this, &PreferencePages::saveClipboardLimit);
  DesktopUi::row(
      controls, limit, text("Text and images. Changes restart sharing.", "文字和图片共用同一限制，修改后将重新启动共享"),
      m_limit, "image"
  );

  m_managedSharing = panel(layout);
  m_managedBy = note();
  m_managedBy->setWordWrap(false);
  DesktopUi::row(
      DesktopUi::group(content(m_managedSharing)), sharing,
      text("Text and images share one size limit", "文字和图片共用同一大小限制"), m_managedBy, "clipboard"
  );

  layout->addSpacing(2);
  layout->addWidget(DesktopUi::heading(text("Test sharing", "同步测试")));
  layout->addWidget(note(text(
      "Copy text here and paste it on another computer, then try the reverse. Copy replaces your clipboard.",
      "复制后到另一台设备粘贴，再反向试一次。点击复制会替换本机剪贴板内容。"
  )));
  auto *tests = new QHBoxLayout;
  tests->setSpacing(14);
  tests->addWidget(testPanel(true), 1);
  tests->addWidget(testPanel(false), 1);
  layout->addLayout(tests);
  layout->addStretch();
  return page;
}

QWidget *PreferencePages::generalPage()
{
  auto *page = new QWidget;
  auto *layout = content(page);
  addConnectionRows(layout);
  layout->addSpacing(2);
  layout->addWidget(DesktopUi::heading(text("App preferences", "应用偏好")));
  auto *group = DesktopUi::group(layout);
  m_theme = DesktopUi::themePicker();
  m_theme->setMinimumWidth(156);
  connect(m_theme->findChild<QButtonGroup *>(), &QButtonGroup::idClicked, this, &PreferencePages::themeRequested);
  DesktopUi::row(group, text("Appearance", "外观"), text("Choose a color scheme", "选择界面配色"), m_theme);
  const auto hide = text("Hide window on launch", "启动时隐藏窗口");
  DesktopUi::row(group, hide, text("Start Deskflow in the background", "打开 Deskflow 时在后台运行"),
                 boundToggle(Settings::Gui::Autohide, hide));
#ifdef Q_OS_MACOS
  const auto tray = text("Keep in menu bar on close", "关闭窗口时保留在菜单栏");
#else
  const auto tray = text("Keep in system tray on close", "关闭窗口时保留在系统托盘");
#endif
  DesktopUi::row(group, tray, text("Keep sharing with the window closed", "启用后关闭窗口仍可继续共享键鼠"),
                 boundToggle(Settings::Gui::CloseToTray, tray));
  auto *advanced = action(text("Advanced settings…", "详细设置…"));
  connect(advanced, &QPushButton::clicked, this, &PreferencePages::settingsRequested);
  layout->addWidget(advanced, 0, Qt::AlignRight);
  layout->addStretch();
  return page;
}

void PreferencePages::addConnectionRows(QVBoxLayout *layout)
{
  layout->addWidget(DesktopUi::heading(text("Device and connection", "设备与连接")));
  m_clientConnection = panel(layout);
  m_serverConnection = panel(layout);
  auto *clientRows = DesktopUi::group(content(m_clientConnection));
  auto *serverRows = DesktopUi::group(content(m_serverConnection));
  for (auto *rows : {clientRows, serverRows}) {
    auto *name = action({}, "link");
    m_names.append(name);
    connect(name, &QPushButton::clicked, this, &PreferencePages::connectionRequested);
#ifdef Q_OS_MACOS
    const QString symbol = "apple";
#elif defined(Q_OS_WIN)
    const QString symbol = "win";
#else
    const QString symbol = "tray";
#endif
    DesktopUi::row(rows, text("Computer name", "本机名称"), {}, name, symbol);
  }
  m_remote = action({}, "link");
  connect(m_remote, &QPushButton::clicked, this, &PreferencePages::connectionRequested);
  DesktopUi::row(clientRows, text("Server", "主控电脑"), {}, m_remote, "screens");
  const auto retry = text("Adaptive retry interval", "自动调整重连间隔");
  DesktopUi::row(
      clientRows, retry, text("Retry less often after repeated failures", "多次连接失败后，逐步延长重试间隔"),
      boundToggle(Settings::Client::DynamicConnectionRetry, retry), "retry"
  );
  m_port = action({}, "link");
  connect(m_port, &QPushButton::clicked, this, &PreferencePages::settingsRequested);
  DesktopUi::row(serverRows, text("Listening port", "监听端口"), {}, m_port, "screens");
}

bool PreferencePages::hasExternalConfig() const
{
  return m_isServer && Settings::value(Settings::Server::ExternalConfig).toBool();
}

void PreferencePages::refresh(bool isServer)
{
  m_isServer = isServer;
  const bool isWritable = Settings::isWritable();
  for (auto it = m_toggles.constBegin(); it != m_toggles.constEnd(); ++it) {
    it.value()->setChecked(Settings::value(it.key()).toBool());
    it.value()->setEnabled(isWritable);
  }
  refreshMappings();
  refreshSwitchDelay();
  refreshClipboard();
  refreshConnection();
}

void PreferencePages::refreshMappings()
{
  const bool isInternal = m_isServer && !hasExternalConfig();
  syncTargets(m_devices, isInternal ? m_config : nullptr);
  m_devices->setVisible(isInternal && m_devices->count() > 0);
#ifdef Q_OS_WIN
  m_mappingHeading->setText(text("Modifier mapping", "修饰键映射"));
  m_mappings->setVisible(m_devices->count() > 0);
  if (!m_isServer) {
    m_mappingNote->setText(text("The server sets the keys and edge delay for this PC.",
                                "这台电脑收到的按键映射和边缘停留时间由主控电脑设置。"));
    return;
  }
#else
  m_mappings->setVisible(!m_isServer || m_devices->count() > 0);
  m_mappingHeading->setText(
      m_isServer ? text("Modifier mapping", "修饰键映射") : text("Windows to Mac preset", "修饰键映射 · Windows 到 Mac 预设")
  );
#endif
  if (hasExternalConfig()) {
    m_mappingNote->setText(
        text("Edit the external configuration file to change key mapping and switching.",
             "请在主控端的外部配置文件中调整修饰键和切屏设置。")
    );
    return;
  }
  if (m_isServer && m_devices->count() == 0) {
    m_mappingNote->setText(
        text("Add a computer in server settings to see its keys.", "在主控端配置中添加设备后，可查看对应的键位。")
    );
    return;
  }
  showSelectedMapping();
}

void PreferencePages::showSelectedMapping()
{
  const auto keys = m_isServer ? m_devices->currentData().value<QList<int>>() : Settings::macModifiers();
  const bool isMac = !m_isServer || Settings::isMacClient(m_devices->currentText());
  m_devices->setToolTip(Qt::convertFromPlainText(m_devices->currentText()));
  for (int index = 0; auto source : kSourceKeys) {
    const auto value = keys.value(static_cast<int>(source), static_cast<int>(source));
    auto *target = m_targets.at(index++);
    target->setText(modifierTitle(value, isMac));
    target->setAccessibleDescription(target->text());
  }
#ifdef Q_OS_WIN
  if (m_isServer && Settings::usesAutomaticModifiers(m_devices->currentText())) {
    m_mappingNote->setText(
        text("Preview by name. Keys adapt to the connected platform. Double-click a device in server settings to edit.",
             "当前按设备名预览。连接后自动匹配对端系统，可在主控端配置中双击设备修改。")
    );
    return;
  }
#endif
  if (m_isServer) {
    m_mappingNote->setText(
        text("Preview only. Double-click a device in server settings to edit its keys.",
             "这里预览设备配置。请在主控端配置中双击目标设备修改键位。")
    );
  } else {
    m_mappingNote->setText(
        text("This is a preset. The server controls actual keys and edge delay for each device.",
             "以上为内置预设。实际键位和边缘停留时间由主控电脑设置。")
    );
  }
}

void PreferencePages::refreshSwitchDelay()
{
  m_clientMouse->setVisible(!m_isServer);
  m_mouseHeading->setVisible(!hasExternalConfig());
  m_serverMouse->setVisible(m_isServer && !hasExternalConfig());
  m_roleOptions->setText(m_isServer ? text("Server settings…", "主控端配置…") : text("Client settings…", "客户端配置…"));
  selectOption(m_delay, currentDelay(), text(" ms", " 毫秒"));
  m_delay->setEnabled(Settings::isWritable());
}

void PreferencePages::refreshClipboard()
{
  const bool isLocal = m_isServer && !hasExternalConfig();
  m_sharing->setVisible(isLocal);
  m_managedSharing->setVisible(!isLocal);
  m_managedBy->setText(hasExternalConfig() ? text("External configuration", "由外部配置管理")
                                           : text("Managed by server", "由主控电脑管理"));
  m_managedBy->setAccessibleDescription(m_managedBy->text());
  const auto size = Settings::value(Settings::Server::ClipboardSize).toInt();
  const bool isSharing = size > 0 && Settings::value(Settings::Server::EnableClipboard).toBool();
  m_toggles.value(Settings::Server::EnableClipboard)->setChecked(isSharing);
  selectOption(m_limit, size, " MiB");
  m_limit->setEnabled(Settings::isWritable() && isSharing);
}

void PreferencePages::refreshConnection()
{
  m_clientConnection->setVisible(!m_isServer);
  m_serverConnection->setVisible(m_isServer);
  const auto local = Settings::value(Settings::Core::ComputerName).toString();
  for (auto *button : m_names)
    setValueLabel(button, local);
  const auto host = Settings::value(Settings::Client::RemoteHost).toString();
  const auto port = Settings::value(Settings::Core::Port).toString();
  setValueLabel(m_port, port);
  setValueLabel(m_remote, host.isEmpty() ? text("Set address", "设置地址") : host + " · " + port);
}

void PreferencePages::saveToggle(const QString &key, bool isChecked)
{
  const bool isGui = key == Settings::Gui::CloseToTray || key == Settings::Gui::Autohide;
  const bool isServerKey = key == Settings::Server::EnableClipboard || key == Settings::Server::EnableSwitchDoubleTap;
  if (!Settings::isWritable() || (!isGui && (m_isServer != isServerKey || hasExternalConfig()))) {
    refresh(m_isServer);
    return;
  }
  if (key == Settings::Server::EnableClipboard) {
    if (isChecked && Settings::value(Settings::Server::ClipboardSize).toInt() <= 0)
      Settings::setValue(Settings::Server::ClipboardSize, Settings::defaultValue(Settings::Server::ClipboardSize));
    Settings::setValue(Settings::Server::XdpRestoreToken, QString());
    Settings::setValue(Settings::Server::XdpClipboardRetried, false);
  }
  Settings::setValue(key, isChecked);
  applyChange(!isGui);
}

void PreferencePages::saveSwitchDelay()
{
  if (!m_isServer || hasExternalConfig() || !Settings::isWritable()) {
    refreshSwitchDelay();
    return;
  }
  const int ms = m_delay->currentData().toInt();
  if (currentDelay() == ms)
    return;
  if (ms > 0)
    Settings::setValue(Settings::Server::SwitchDelay, ms);
  Settings::setValue(Settings::Server::EnableSwitchDelay, ms > 0);
  applyChange(true);
}

void PreferencePages::saveClipboardLimit()
{
  const int size = m_limit->currentData().toInt();
  const bool canEdit = m_isServer && !hasExternalConfig() && Settings::isWritable() &&
                       Settings::value(Settings::Server::EnableClipboard).toBool();
  if (!canEdit || size < 1 || size > kMaximumClipboardMiB) {
    refreshClipboard();
    return;
  }
  if (Settings::value(Settings::Server::ClipboardSize).toInt() == size)
    return;
  Settings::setValue(Settings::Server::ClipboardSize, size);
  applyChange(true);
}

void PreferencePages::applyChange(bool shouldRestart)
{
  refresh(m_isServer);
  Q_EMIT preferencesChanged();
  if (shouldRestart)
    Q_EMIT coreRestartRequested();
}
