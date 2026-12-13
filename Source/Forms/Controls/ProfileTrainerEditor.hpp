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

#ifndef PROFILETRAINEREDITOR_HPP
#define PROFILETRAINEREDITOR_HPP
#include <Core/Util/Global.hpp>
#include <QWidget>
#include <optional>

class Profile;
class QComboBox;
class QLabel;
class QLineEdit;
class TextBox;

class ProfileTrainerEditor : public QWidget
{
public:
    explicit ProfileTrainerEditor(QWidget *parent = nullptr);

    void setProfile(const Profile &profile);
    bool validate();
    u16 getTID() const;
    u16 getSID() const;
    std::optional<u16> getTrainerXorOverride() const;

private:
    QComboBox *mode;
    TextBox *tid;
    TextBox *sid;
    QLineEdit *tsv;
    QLineEdit *trv;
};

void setProfileTrainerLabels(const Profile &profile, QLabel *tidLabel, QLabel *sidLabel, QLabel *tidValue, QLabel *sidValue);

#endif // PROFILETRAINEREDITOR_HPP
