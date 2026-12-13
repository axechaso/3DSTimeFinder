/*
 * This file is part of 3DSTimeFinder
 * Copyright (C) 2019-2024 by Admiral_Fish
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

#include "ProfileTrainerEditor.hpp"
#include "TextBox.hpp"
#include <Core/Parents/Profile.hpp>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QRegularExpression>
#include <QStackedWidget>
#include <QVBoxLayout>

ProfileTrainerEditor::ProfileTrainerEditor(QWidget *parent) : QWidget(parent)
{
    mode = new QComboBox(this);
    mode->setObjectName("trainerMode");
    mode->addItems({ tr("TID / SID"), tr("TSV / TRV") });

    auto *pages = new QStackedWidget(this);
    auto *idPage = new QWidget(pages);
    auto *idLayout = new QFormLayout(idPage);
    idLayout->setContentsMargins(0, 0, 0, 0);
    tid = new TextBox(idPage);
    tid->setObjectName("trainerTID");
    tid->setValues(InputType::ID);
    sid = new TextBox(idPage);
    sid->setObjectName("trainerSID");
    sid->setValues(InputType::ID);
    idLayout->addRow(tr("TID"), tid);
    idLayout->addRow(tr("SID"), sid);
    pages->addWidget(idPage);

    auto *shinyPage = new QWidget(pages);
    auto *shinyLayout = new QFormLayout(shinyPage);
    shinyLayout->setContentsMargins(0, 0, 0, 0);
    tsv = new QLineEdit(shinyPage);
    tsv->setObjectName("trainerTSV");
    tsv->setPlaceholderText(tr("0-4095"));
    trv = new QLineEdit(shinyPage);
    trv->setObjectName("trainerTRV");
    trv->setPlaceholderText(tr("0-F"));
    trv->setToolTip(tr("One hexadecimal digit from 0 to F"));
    shinyLayout->addRow(tr("TSV"), tsv);
    shinyLayout->addRow(tr("TRV"), trv);
    pages->addWidget(shinyPage);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(mode);
    layout->addWidget(pages);
    connect(mode, &QComboBox::currentIndexChanged, pages, &QStackedWidget::setCurrentIndex);
    setFocusProxy(mode);
}

void ProfileTrainerEditor::setProfile(const Profile &profile)
{
    tid->setText(QString::number(profile.getTID()));
    sid->setText(QString::number(profile.getSID()));
    tsv->setText(QString::number(profile.getTSV()));
    trv->setText(QString::number(profile.getTRV(), 16).toUpper());
    mode->setCurrentIndex(profile.usesTSVTRV() ? 1 : 0);
}

bool ProfileTrainerEditor::validate()
{
    if (mode->currentIndex() == 0)
    {
        return true;
    }

    static const QRegularExpression tsvFormat(R"(\A[0-9]{1,4}\z)");
    static const QRegularExpression trvFormat(R"(\A[0-9A-Fa-f]\z)");
    if (!tsvFormat.match(tsv->text()).hasMatch() || tsv->text().toUShort() > 4095)
    {
        QMessageBox::warning(this, tr("Invalid TSV"), tr("Enter a decimal TSV from 0 to 4095."));
        tsv->setFocus();
        return false;
    }
    if (!trvFormat.match(trv->text()).hasMatch())
    {
        QMessageBox::warning(this, tr("Invalid TRV"), tr("Enter one hexadecimal digit from 0 to F."));
        trv->setFocus();
        return false;
    }
    return true;
}

u16 ProfileTrainerEditor::getTID() const
{
    return tid->getUShort();
}

u16 ProfileTrainerEditor::getSID() const
{
    return sid->getUShort();
}

std::optional<u16> ProfileTrainerEditor::getTrainerXorOverride() const
{
    if (mode->currentIndex() == 0)
    {
        return std::nullopt;
    }

    return static_cast<u16>((tsv->text().toUShort() << 4) | trv->text().toUShort(nullptr, 16));
}

void setProfileTrainerLabels(const Profile &profile, QLabel *tidLabel, QLabel *sidLabel, QLabel *tidValue, QLabel *sidValue)
{
    const bool useTSVTRV = profile.usesTSVTRV();
    tidLabel->setText(useTSVTRV ? QObject::tr("TSV") : QObject::tr("TID"));
    sidLabel->setText(useTSVTRV ? QObject::tr("TRV") : QObject::tr("SID"));
    tidValue->setText(QString::number(useTSVTRV ? profile.getTSV() : profile.getTID()));
    sidValue->setText(useTSVTRV ? QString::number(profile.getTRV(), 16).toUpper() : QString::number(profile.getSID()));
}
