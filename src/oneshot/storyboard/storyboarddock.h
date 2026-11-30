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

#ifndef ONESHOT_STORYBOARDDOCK_H
#define ONESHOT_STORYBOARDDOCK_H

#include <QDockWidget>
#include <QHash>
#include <QVariantList>

class QQuickWidget;

namespace Oneshot {

// The storyboard strip above the timeline: one card per shot (thumbnail, title, duration,
// status, reference badge, takes), with quick actions. Clicking a card selects the shot, so
// ⌘K edits that shot. Shown only while the project has a storyboard.
// UI: src/qml/views/oneshot/storyboard.qml.
class StoryboardDock : public QDockWidget
{
    Q_OBJECT
    Q_PROPERTY(QVariantList cards READ cards NOTIFY changed)
    Q_PROPERTY(QString selected READ selected NOTIFY changed)

public:
    explicit StoryboardDock(QWidget *parent = nullptr);

    QVariantList cards() const;
    QString selected() const;

    Q_INVOKABLE void select(const QString &shot);
    // Quick actions; they go through the gateway (spend approval included) as "You".
    Q_INVOKABLE void keyframe(const QString &shot);
    Q_INVOKABLE void generate(const QString &shot, const QString &quality);
    Q_INVOKABLE void chooseTake(const QString &shot, int take);

signals:
    void changed();
    void hasShotsChanged(bool hasShots);

private:
    void run(const QString &tool, const QJsonObject &arguments);

    QQuickWidget *m_qview;
    QHash<QString, QString> m_busy; // shot → "keyframe" / "draft" / "final"
    bool m_hasShots = false;
};

} // namespace Oneshot

#endif // ONESHOT_STORYBOARDDOCK_H
