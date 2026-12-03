/*
 * Copyright (c) 2026 Meltytech, LLC
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef ONESHOT_TOPBAR_H
#define ONESHOT_TOPBAR_H

#include <QWidget>

class QLabel;
class QProgressBar;
class QPushButton;

namespace Oneshot {

// The header from the mockup: logo, project file, Ask/Review/Oneshot, 5-hour usage, Export.
class TopBar : public QWidget
{
    Q_OBJECT

public:
    explicit TopBar(QWidget *parent = nullptr);

signals:
    void exportRequested();
    // The plan chip was clicked: show the account popup.
    void accountRequested();

private:
    void syncMode();
    void updateFile();

    QLabel *m_file;
    QPushButton *m_modes[3];
    QProgressBar *m_meter;
    QLabel *m_meterValue;
    QPushButton *m_plan;
};

} // namespace Oneshot

#endif // ONESHOT_TOPBAR_H
