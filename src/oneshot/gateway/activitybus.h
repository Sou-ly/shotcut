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

#ifndef ONESHOT_ACTIVITYBUS_H
#define ONESHOT_ACTIVITYBUS_H

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>

namespace Oneshot {

// One thing an agent did or is about to do. Same shape in-process (Qt signal) and,
// later, over MCP notifications. See docs/design/blueprint.html, "Making it feel alive".
struct ActivityEvent
{
    enum Phase { Intent, Applied, Pending, Committed, Rejected, Failed };

    quint64 seq = 0;
    QString turn;  // agent turn id, e.g. "t_3"; empty for one-off calls
    QString actor; // "Oneshot" (the agent), "Claude Code · mcp", ...
    Phase phase = Intent;
    QString tool;       // tool name
    QJsonArray targets; // [{kind: "clip", track: 0, clip: 2}, {kind: "time", seconds: 4.5}]
    QString summary;    // one line for the activity feed
    QDateTime at;

    static QString phaseName(Phase p);
    QJsonObject toJson() const;
};

// Process-wide event stream. Everything that changes the project on an agent's behalf
// posts here through the ToolGateway; the agent panel and the presence layer listen.
class ActivityBus : public QObject
{
    Q_OBJECT

public:
    static ActivityBus &instance();

    // Fills seq and timestamp, then emits posted().
    ActivityEvent post(ActivityEvent event);

signals:
    void posted(const Oneshot::ActivityEvent &event);

private:
    explicit ActivityBus(QObject *parent = nullptr);
    quint64 m_seq = 0;
};

} // namespace Oneshot

Q_DECLARE_METATYPE(Oneshot::ActivityEvent)

#endif // ONESHOT_ACTIVITYBUS_H
