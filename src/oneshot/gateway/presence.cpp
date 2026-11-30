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

#include "presence.h"

#include <QDateTime>
#include <QJsonObject>
#include <QTimer>

namespace Oneshot {

namespace {
constexpr int kFadeMs = 2500;
QString key(int track, int clip)
{
    return QStringLiteral("%1:%2").arg(track).arg(clip);
}
} // namespace

Presence &Presence::instance()
{
    static Presence presence;
    return presence;
}

Presence::Presence(QObject *parent)
    : QObject(parent)
    , m_fadeTimer(new QTimer(this))
{
    m_fadeTimer->setInterval(250);
    connect(m_fadeTimer, &QTimer::timeout, this, [this]() {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        bool any = false;
        for (auto it = m_marks.begin(); it != m_marks.end();) {
            if (it->untilMs && it->untilMs <= now) {
                it = m_marks.erase(it);
                any = true;
            } else {
                ++it;
            }
        }
        if (any)
            bump();
        bool timed = false;
        for (const auto &m : m_marks)
            timed = timed || m.untilMs;
        if (!timed)
            m_fadeTimer->stop();
    });
    connect(&ActivityBus::instance(), &ActivityBus::posted, this, &Presence::onEvent);
}

QString Presence::stateFor(int trackIndex, int clipIndex) const
{
    return m_marks.value(key(trackIndex, clipIndex)).state;
}

void Presence::bump()
{
    ++m_revision;
    emit changed();
}

void Presence::setState(const QJsonArray &targets, const QString &state, const QString &turn)
{
    for (const auto &v : targets) {
        const QJsonObject t = v.toObject();
        if (t.value("kind").toString() != QLatin1String("clip"))
            continue;
        Mark m;
        m.state = state;
        m.turn = turn;
        if (state == QLatin1String("changed"))
            m.untilMs = QDateTime::currentMSecsSinceEpoch() + kFadeMs;
        m_marks.insert(key(t.value("track").toInt(), t.value("clip").toInt()), m);
    }
    if (state == QLatin1String("changed"))
        m_fadeTimer->start();
}

void Presence::onEvent(const ActivityEvent &e)
{
    m_actor = e.actor;
    switch (e.phase) {
    case ActivityEvent::Intent:
        setState(e.targets, QStringLiteral("working"), e.turn);
        break;
    case ActivityEvent::Applied:
        // In a Review turn the marks stay until the turn is accepted or rejected.
        setState(e.targets, QStringLiteral("changed"), e.turn);
        break;
    case ActivityEvent::Pending:
        for (auto &m : m_marks) {
            if (m.turn == e.turn) {
                m.state = QStringLiteral("pending");
                m.untilMs = 0;
            }
        }
        break;
    case ActivityEvent::Committed:
    case ActivityEvent::Rejected:
        for (auto it = m_marks.begin(); it != m_marks.end();) {
            if (!e.turn.isEmpty() && it->turn == e.turn && it->state == QLatin1String("pending"))
                it = m_marks.erase(it);
            else
                ++it;
        }
        break;
    case ActivityEvent::Failed:
        for (const auto &v : e.targets) {
            const QJsonObject t = v.toObject();
            m_marks.remove(key(t.value("track").toInt(), t.value("clip").toInt()));
        }
        break;
    }
    bump();
}

} // namespace Oneshot
