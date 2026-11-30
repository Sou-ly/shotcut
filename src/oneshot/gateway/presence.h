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

#ifndef ONESHOT_PRESENCE_H
#define ONESHOT_PRESENCE_H

#include "oneshot/gateway/activitybus.h"

#include <QHash>
#include <QObject>
#include <QString>

class QTimer;

namespace Oneshot {

// Turns Activity Bus events into per-clip highlight state for the timeline QML.
// Clip.qml binds:  agentState: oneshotPresence.revision, oneshotPresence.stateFor(trackIndex, index)
// States: "" (none), "working" (tool running), "changed" (just applied, fades), "pending" (review).
class Presence : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(QString actor READ actor NOTIFY changed)

public:
    static Presence &instance();

    int revision() const { return m_revision; }
    QString actor() const { return m_actor; }
    Q_INVOKABLE QString stateFor(int trackIndex, int clipIndex) const;

signals:
    void changed();

private:
    explicit Presence(QObject *parent = nullptr);
    void onEvent(const Oneshot::ActivityEvent &event);
    void setState(const QJsonArray &targets, const QString &state, const QString &turn);
    void bump();

    struct Mark
    {
        QString state;
        QString turn;
        qint64 untilMs = 0; // 0 = until cleared by an event
    };
    QHash<QString, Mark> m_marks; // key "track:clip"
    QString m_actor;
    int m_revision = 0;
    QTimer *m_fadeTimer;
};

} // namespace Oneshot

#endif // ONESHOT_PRESENCE_H
