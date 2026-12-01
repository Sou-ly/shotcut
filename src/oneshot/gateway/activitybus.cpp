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

#include "activitybus.h"

#include "Logger.h"

#include <QJsonDocument>

namespace Oneshot {

QString ActivityEvent::phaseName(Phase p)
{
    switch (p) {
    case Intent:
        return QStringLiteral("intent");
    case Applied:
        return QStringLiteral("applied");
    case Pending:
        return QStringLiteral("pending");
    case Committed:
        return QStringLiteral("committed");
    case Rejected:
        return QStringLiteral("rejected");
    case Failed:
    default:
        return QStringLiteral("failed");
    }
}

QJsonObject ActivityEvent::toJson() const
{
    return QJsonObject{{"seq", qint64(seq)},
                       {"turn", turn},
                       {"actor", actor},
                       {"phase", phaseName(phase)},
                       {"tool", tool},
                       {"targets", targets},
                       {"summary", summary},
                       {"at", at.toString(Qt::ISODateWithMs)}};
}

ActivityBus &ActivityBus::instance()
{
    static ActivityBus bus;
    return bus;
}

ActivityBus::ActivityBus(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<Oneshot::ActivityEvent>();
}

ActivityEvent ActivityBus::post(ActivityEvent event)
{
    event.seq = ++m_seq;
    event.at = QDateTime::currentDateTimeUtc();
    LOG_INFO() << "[activity]"
               << QJsonDocument(event.toJson()).toJson(QJsonDocument::Compact).constData();
    emit posted(event);
    return event;
}

} // namespace Oneshot
