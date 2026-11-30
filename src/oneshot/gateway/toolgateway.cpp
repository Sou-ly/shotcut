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

#include "toolgateway.h"

#include "Logger.h"
#include "mainwindow.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QUndoStack>

namespace Oneshot {

QJsonArray targetsFromArguments(const QJsonObject &a)
{
    QJsonArray targets;
    if (a.contains("track") && a.contains("clip")) {
        targets.append(QJsonObject{{"kind", "clip"}, {"track", a.value("track")}, {"clip", a.value("clip")}});
    } else if (a.contains("track")) {
        targets.append(QJsonObject{{"kind", "track"}, {"track", a.value("track")}});
    }
    for (const char *key : {"at_seconds", "to_seconds"}) {
        if (a.contains(key))
            targets.append(QJsonObject{{"kind", "time"}, {"seconds", a.value(key)}});
    }
    return targets;
}

namespace {

// "split_clip track 0 clip 2 at 4.5s" style line for the feed.
QString describe(const QString &tool, const QJsonObject &a)
{
    QStringList parts{tool};
    for (auto it = a.begin(); it != a.end(); ++it) {
        if (it.key() == "path" || it.key() == "prompt") {
            QString s = it.value().toString();
            if (it.key() == "path")
                s = s.section('/', -1);
            parts << QStringLiteral("%1 \"%2\"").arg(it.key(), s.left(40));
        } else if (it.value().isDouble() || it.value().isBool() || it.value().isString()) {
            parts << QStringLiteral("%1=%2").arg(it.key(), it.value().toVariant().toString());
        }
    }
    return parts.join(' ');
}

} // namespace

ToolGateway &ToolGateway::instance()
{
    static ToolGateway gateway;
    return gateway;
}

ToolGateway::ToolGateway(QObject *parent)
    : QObject(parent)
{}

void ToolGateway::registerTool(const GatewayTool &tool)
{
    m_tools.insert(tool.definition.name, tool);
}

bool ToolGateway::hasTool(const QString &name) const
{
    return m_tools.contains(name);
}

bool ToolGateway::isWriteTool(const QString &name) const
{
    return m_tools.value(name).writes;
}

QList<Shotcut::Mcp::ToolDefinition> ToolGateway::definitions(bool includeWrites) const
{
    QList<Shotcut::Mcp::ToolDefinition> out;
    for (const auto &t : m_tools) {
        if (includeWrites || !t.writes)
            out.append(t.definition);
    }
    return out;
}

void ToolGateway::post(ActivityEvent::Phase phase,
                       const QString &actor,
                       const QString &tool,
                       const QJsonArray &targets,
                       const QString &summary,
                       const QString &turn)
{
    ActivityEvent e;
    e.phase = phase;
    e.actor = actor;
    e.tool = tool;
    e.targets = targets;
    e.summary = summary;
    e.turn = turn;
    ActivityBus::instance().post(e);
}

QJsonObject ToolGateway::call(const QString &actor,
                              const QString &name,
                              const QJsonObject &arguments,
                              QString *error)
{
    auto fail = [&](const QString &message) {
        if (error)
            *error = message;
        post(ActivityEvent::Failed, actor, name, targetsFromArguments(arguments), message, m_turnId);
        return QJsonObject{{"error", message}};
    };
    if (!m_tools.contains(name))
        return fail(tr("Unknown tool %1.").arg(name));
    const GatewayTool tool = m_tools.value(name);
    // A call from outside a turn (e.g. MCP) is applied directly, like Oneshot mode.
    const Policy policy = inTurn() ? m_policy : Policy::Oneshot;
    if (tool.writes && policy == Policy::Ask)
        return fail(tr("Ask mode is read-only. Switch to Review or Oneshot to edit."));

    const QString summary = describe(name, arguments);
    const QString turn = inTurn() ? m_turnId : QString();
    if (tool.writes)
        post(ActivityEvent::Intent, actor, name, targetsFromArguments(arguments), summary, turn);

    if (tool.writes && inTurn() && !m_macroOpen) {
        MAIN.undoStack()->beginMacro(m_turnTitle);
        m_macroOpen = true;
    }

    QJsonObject result;
    try {
        result = tool.definition.handler ? tool.definition.handler(arguments)
                                         : QJsonObject{{"error", "tool has no handler"}};
    } catch (const std::exception &e) {
        result = QJsonObject{{"error", QString::fromUtf8(e.what())}};
    }

    if (result.contains("error")) {
        const QString message = result.value("error").toString();
        if (error)
            *error = message;
        if (tool.writes)
            post(ActivityEvent::Failed, actor, name, targetsFromArguments(arguments), message, turn);
        return result;
    }
    if (tool.writes) {
        ++m_turnWrites;
        const QJsonArray targets = result.contains("targets") ? result.value("targets").toArray()
                                                              : targetsFromArguments(arguments);
        post(ActivityEvent::Applied, actor, name, targets, summary, turn);
        if (!inTurn())
            post(ActivityEvent::Committed, actor, name, targets, summary, turn);
    }
    return result;
}

void ToolGateway::beginTurn(const QString &turnId, const QString &actor, Policy policy, const QString &title)
{
    if (inTurn())
        endTurn();
    // Starting a new turn settles whatever was still pending.
    if (!m_pendingTurn.isEmpty())
        acceptPending();
    m_turnId = turnId;
    m_turnActor = actor;
    m_policy = policy;
    m_turnTitle = title.isEmpty() ? tr("Oneshot agent turn") : title;
    m_macroOpen = false;
    m_turnWrites = 0;
}

void ToolGateway::endTurn()
{
    if (!inTurn())
        return;
    if (m_macroOpen) {
        MAIN.undoStack()->endMacro();
        m_macroOpen = false;
    }
    const QString turn = m_turnId;
    m_turnId.clear();
    if (m_turnWrites == 0)
        return;
    if (m_policy == Policy::Review) {
        m_pendingTurn = turn;
        m_pendingActor = m_turnActor;
        m_pendingUndoIndex = MAIN.undoStack()->index();
        post(ActivityEvent::Pending, m_turnActor, QString(), {}, tr("%n change(s) waiting for review", nullptr, m_turnWrites), turn);
        emit pendingChanged();
    } else {
        post(ActivityEvent::Committed, m_turnActor, QString(), {}, tr("%n change(s) committed", nullptr, m_turnWrites), turn);
    }
}

void ToolGateway::acceptPending()
{
    if (m_pendingTurn.isEmpty())
        return;
    post(ActivityEvent::Committed, m_pendingActor, QString(), {}, tr("Accepted"), m_pendingTurn);
    m_pendingTurn.clear();
    emit pendingChanged();
}

bool ToolGateway::rejectPending(QString *error)
{
    if (m_pendingTurn.isEmpty())
        return false;
    auto *stack = MAIN.undoStack();
    if (stack->index() != m_pendingUndoIndex) {
        if (error)
            *error = tr("Other edits happened after this turn. Use Undo in the History panel.");
        return false;
    }
    stack->undo();
    post(ActivityEvent::Rejected, m_pendingActor, QString(), {}, tr("Rejected and undone"), m_pendingTurn);
    m_pendingTurn.clear();
    emit pendingChanged();
    return true;
}

} // namespace Oneshot
