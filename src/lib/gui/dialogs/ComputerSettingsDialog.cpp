/*
 * Deskflow 设备设置对话框，预览客户端键位并在确认后写回模型。
 * SPDX-FileCopyrightText: (C) 2012 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2008 Volker Lanz <vl@fidra.de>
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include <array>

#include <QMessageBox>
#include <QSignalBlocker>

#include "ComputerSettingsDialog.h"
#include "common/Settings.h"
#include "gui/config/Computer.h"
#include "gui/widgets/NewComputerWidget.h"
#include "ui_ComputerSettingsDialog.h"
#include "validators/AliasValidator.h"
#include "validators/ComputerLineNameValidator.h"
#include "validators/ValidationError.h"

using enum ComputerConfig::SwitchCorner;
using enum ComputerConfig::Fix;

namespace {
#ifdef Q_OS_WIN
constexpr char kManualModifier[] = "manualModifier";
#endif
/// 从对话框 ui 按 KeyboardModifier 源键顺序取得下拉框，不抛异常。
std::array<QComboBox *, static_cast<std::size_t>(KeyboardModifier::None)>
modifierBoxes(const Ui::ComputerSettingsDialog &ui) noexcept
{
  return {ui.comboShift, ui.comboCtrl, ui.comboAlt, ui.comboMeta, ui.comboSuper, ui.comboAltGr};
}
} // namespace

ComputerSettingsDialog::~ComputerSettingsDialog() = default;

ComputerSettingsDialog::ComputerSettingsDialog(QWidget *parent, Computer *computer, const ComputerList *computers)
    : QDialog(parent, Qt::WindowTitleHint | Qt::WindowSystemMenuHint),
      ui{std::make_unique<Ui::ComputerSettingsDialog>()},
      m_computer(computer)
{

  ui->setupUi(this);
  ui->buttonBox->button(QDialogButtonBox::Cancel)->setFocus();

  ui->lineNameEdit->setText(m_computer->name());

  const auto valNameError = new validators::ValidationError(this, ui->lblNameError);
  const auto valName = new validators::ComputerLineNameValidator(ui->lineNameEdit, valNameError, computers);
  ui->lineNameEdit->setValidator(valName);

  const auto valAliasError = new validators::ValidationError(this, ui->lblAliasError);
  const auto valAlias = new validators::AliasValidator(ui->lineAddAlias, valAliasError);
  ui->lineAddAlias->setValidator(valAlias);

  for (int i = 0; i < m_computer->aliases().count(); i++)
    new QListWidgetItem(m_computer->aliases()[i], ui->listAliases);

  const auto boxes = modifierBoxes(*ui);
  for (int i = 0; auto *box : boxes)
    box->setCurrentIndex(m_computer->modifier(i++));

#ifdef Q_OS_WIN
  ui->btnApplyMac->setVisible(!m_computer->isServer());
  if (!m_computer->isServer()) {
    // 拖放新设备时名称为本地化的占位符。已存储的同名设备仍沿用手动配置。
    const bool placeholder = m_computer->name() == NewComputerWidget::tr("Unnamed") &&
                             !Settings::knownComputers().contains(m_computer->name());
    if (m_computer->m_autoModifiers || m_computer->isNull()) {
      ui->groupModifers->setTitle(tr("修饰键（自动识别 Mac）"));
      ui->groupModifers->setToolTip(tr("连接自维护版 Mac 后自动应用 Mac 键位。手动选择后将保留整套选择。"));
    }
    for (auto *box : boxes) {
      const auto markManual = [this, box] {
        box->setProperty(kManualModifier, true);
        ui->groupModifers->setTitle(tr("修饰键（手动）"));
        ui->groupModifers->setToolTip({});
      };
      connect(box, &QComboBox::currentIndexChanged, this, markManual);
      connect(box, &QComboBox::activated, this, markManual);
      connect(ui->btnApplyMac, &QPushButton::clicked, this, markManual);
    }
    if (m_computer->isNull() || placeholder) {
      // 仅预览尚未手动修改的行。信号阻断避免把自动预览标记成手动选择。
      connect(ui->lineNameEdit, &QLineEdit::textChanged, this, [boxes](const QString &name) {
        const auto values = Settings::computerModifiers(name);
        for (qsizetype i = 0; auto *box : boxes) {
          const QSignalBlocker blocker(box);
          if (!box->property(kManualModifier).toBool())
            box->setCurrentIndex(values.at(i));
          ++i;
        }
      });
    }
    connect(ui->btnApplyMac, &QPushButton::clicked, this, [boxes] {
      const auto values = Settings::macModifiers();
      for (qsizetype i = 0; auto *box : boxes)
        box->setCurrentIndex(values.at(i++));
    });
  }
#else
  ui->btnApplyMac->hide();
#endif

  ui->chkDeadTopLeft->setChecked(m_computer->switchCorner(static_cast<int>(TopLeft)));
  ui->chkDeadTopRight->setChecked(m_computer->switchCorner(static_cast<int>(TopRight)));
  ui->chkDeadBottomLeft->setChecked(m_computer->switchCorner(static_cast<int>(BottomLeft)));
  ui->chkDeadBottomRight->setChecked(m_computer->switchCorner(static_cast<int>(BottomRight)));
  ui->sbSwitchCornerSize->setValue(m_computer->switchCornerSize());

  ui->chkWeakX11Focus->setChecked(Settings::value(Settings::Computer::WeakX11Focus.arg(m_computer->name())).toBool());

  ui->chkFixCapsLock->setChecked(m_computer->fix(CapsLock));
  ui->chkFixNumLock->setChecked(m_computer->fix(NumLock));
  ui->chkFixScrollLock->setChecked(m_computer->fix(ScrollLock));
  ui->chkFixXTest->setChecked(m_computer->fix(XTest));

  connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &ComputerSettingsDialog::accept);
  connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &ComputerSettingsDialog::reject);
  connect(ui->btnAddAlias, &QPushButton::clicked, this, &ComputerSettingsDialog::addAlias);
  connect(ui->btnRemoveAlias, &QPushButton::clicked, this, &ComputerSettingsDialog::removeAlias);
  connect(ui->lineAddAlias, &QLineEdit::textChanged, this, &ComputerSettingsDialog::checkNewAliasName);
  connect(ui->listAliases, &QListWidget::itemSelectionChanged, this, &ComputerSettingsDialog::aliasSelected);
}

void ComputerSettingsDialog::accept()
{
  if (ui->lineNameEdit->text().isEmpty()) {
    QMessageBox::warning(
        this, tr("Computer name is empty"),
        tr("The computer name cannot be empty. "
           "Please either fill in a name or cancel the dialog.")
    );
    return;
  }
  if (!ui->lineNameEdit->hasAcceptableInput()) {
    return;
  }

  QStringList aliases;
  for (int i = 0; i < ui->listAliases->count(); i++) {
    QString alias(ui->listAliases->item(i)->text());
    if (alias == ui->lineNameEdit->text()) {
      QMessageBox::warning(
          this, tr("Computer name matches alias"),
          tr("The computer name cannot be the same as an alias. "
             "Please either remove the alias or change the computer name.")
      );
      return;
    }
    if (!aliases.contains(alias))
      aliases.append(alias);
  }

  // 验证全部通过后再写入，首次命名的默认值不能覆盖对话框中的实际选择。
  m_computer->setName(ui->lineNameEdit->text());
  m_computer->aliases() = aliases;
  for (int i = 0; auto *box : modifierBoxes(*ui)) {
#ifdef Q_OS_WIN
    if (box->property(kManualModifier).toBool())
      m_computer->m_autoModifiers = false;
#endif
    m_computer->setModifier(static_cast<KeyboardModifier>(i++), box->currentIndex());
  }

  m_computer->setSwitchCorner(TopLeft, ui->chkDeadTopLeft->isChecked());
  m_computer->setSwitchCorner(TopRight, ui->chkDeadTopRight->isChecked());
  m_computer->setSwitchCorner(BottomLeft, ui->chkDeadBottomLeft->isChecked());
  m_computer->setSwitchCorner(BottomRight, ui->chkDeadBottomRight->isChecked());
  m_computer->setSwitchCornerSize(ui->sbSwitchCornerSize->value());

  m_computer->setFix(CapsLock, ui->chkFixCapsLock->isChecked());
  m_computer->setFix(NumLock, ui->chkFixNumLock->isChecked());
  m_computer->setFix(ScrollLock, ui->chkFixScrollLock->isChecked());
  m_computer->setFix(XTest, ui->chkFixXTest->isChecked());

  Settings::setValue(Settings::Computer::WeakX11Focus.arg(m_computer->name()), ui->chkWeakX11Focus->isChecked());

  QDialog::accept();
}

void ComputerSettingsDialog::addAlias()
{
  if (!ui->lineAddAlias->text().isEmpty() &&
      ui->listAliases->findItems(ui->lineAddAlias->text(), Qt::MatchFixedString).isEmpty()) {
    new QListWidgetItem(ui->lineAddAlias->text(), ui->listAliases);
    ui->lineAddAlias->clear();
  }
}

void ComputerSettingsDialog::removeAlias() const
{
  QList<QListWidgetItem *> items = ui->listAliases->selectedItems();
  qDeleteAll(items);
}

void ComputerSettingsDialog::checkNewAliasName(const QString &text)
{
  ui->btnAddAlias->setEnabled(!text.isEmpty() && ui->lblAliasError->text().isEmpty());
}

void ComputerSettingsDialog::aliasSelected()
{
  ui->btnRemoveAlias->setEnabled(!ui->listAliases->selectedItems().isEmpty());
}
