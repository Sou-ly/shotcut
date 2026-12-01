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

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QTimer>
#include <QUndoStack>

namespace Oneshot {

QJsonArray targetsFromArguments(const QJsonObject &a)
{
    QJsonArray targets;
    if (a.contains("shot"))
        targets.append(QJsonObject{{"kind", "shot"}, {"shot", a.value("shot")}});
    if (a.contains("track") && a.contains("clip")) {
        targets.append(
            QJsonObject{{"kind", "clip"}, {"track", a.value("track")}, {"clip", a.value("clip")}});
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

QString secs(const QJsonValue &v)
{
    return QString::number(v.toDouble(), 'g', 4) + QLatin1Char('s');
}

// One plain line for the activity feed, e.g. "split clip 2 at 4.5s".
QString describe(const QString &tool, const QJsonObject &a)
{
    const QString clip = QStringLiteral("clip %1").arg(a.value("clip").toInt());
    if (tool == QLatin1String("add_clip"))
        return QStringLiteral("add %1").arg(QFileInfo(a.value("path").toString()).fileName())
               + (a.contains("at_seconds") ? QStringLiteral(" at ") + secs(a.value("at_seconds"))
                                           : QString());
    if (tool == QLatin1String("split_clip"))
        return QStringLiteral("split %1 at %2").arg(clip, secs(a.value("at_seconds")));
    if (tool == QLatin1String("trim_clip")) {
        QStringList parts;
        if (a.contains("trim_start_seconds"))
            parts << QStringLiteral("start −%1").arg(secs(a.value("trim_start_seconds")));
        if (a.contains("trim_end_seconds"))
            parts << QStringLiteral("end −%1").arg(secs(a.value("trim_end_seconds")));
        return QStringLiteral("trim %1 %2").arg(clip, parts.join(", "));
    }
    if (tool == QLatin1String("remove_clip"))
        return QStringLiteral("remove %1").arg(clip)
               + (a.value("ripple").toBool(true) ? QStringLiteral(", close gap") : QString());
    if (tool == QLatin1String("move_clip"))
        return QStringLiteral("move %1 to %2").arg(clip, secs(a.value("to_seconds")));
    if (tool == QLatin1String("add_marker"))
        return QStringLiteral("marker “%1” at %2")
            .arg(a.value("text").toString(), secs(a.value("at_seconds")));
    const QString shot = a.value("shot").toString();
    if (tool == QLatin1String("create_storyboard"))
        return QStringLiteral("storyboard of %1 shots").arg(a.value("shots").toArray().size());
    if (tool == QLatin1String("update_shot"))
        return QStringLiteral("update %1").arg(shot);
    if (tool == QLatin1String("generate_keyframe"))
        return QStringLiteral("%1 keyframe for %2").arg(a.value("which").toString("start"), shot);
    if (tool == QLatin1String("set_reference"))
        return QStringLiteral("reference for %1 · %2")
            .arg(shot, QFileInfo(a.value("path").toString()).fileName());
    if (tool == QLatin1String("generate_shot"))
        return QStringLiteral("%1 %2").arg(a.value("quality").toString("draft"), shot);
    if (tool == QLatin1String("choose_take"))
        return QStringLiteral("take %1 for %2").arg(a.value("take").toInt()).arg(shot);
    if (tool == QLatin1String("fade_in") || tool == QLatin1String("fade_out"))
        return QStringLiteral("%1 %2 %3")
            .arg(tool == QLatin1String("fade_in") ? "fade in" : "fade out",
                 clip,
                 secs(a.value("seconds")));
    if (tool == QLatin1String("set_volume"))
        return QStringLiteral("volume %1 %2 dB").arg(clip).arg(a.value("db").toDouble());
    if (tool == QLatin1String("add_title"))
        return QStringLiteral("title “%1” at %2")
            .arg(a.value("text").toString().left(40), secs(a.value("at_seconds")));
    if (tool == QLatin1String("generate_media"))
        return QStringLiteral("generate %1 · “%2”")
            .arg(a.value("kind").toString(), a.value("prompt").toString().left(40));

    QStringList parts{tool};
    for (auto it = a.begin(); it != a.end(); ++it) {
        if (it.key() == "path" || it.key() == "prompt") {
            QString s = it.value().toString();
            if (it.key() == "path")
                s = QFileInfo(s).fileName();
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
    , m_externalIdle(new QTimer(this))
{
    m_externalIdle->setSingleShot(true);
    m_externalIdle->setInterval(4000);
    connect(m_externalIdle, &QTimer::timeout, this, [this]() {
        if (m_externalTurn) {
            m_externalTurn = false;
            endTurn();
        }
    });
}

void ToolGateway::touchExternalTurn(const QString &actor)
{
    if (!inTurn()) {
        beginTurn(QStringLiteral("x_%1").arg(++m_externalTurns),
                  actor,
                  mode(),
                  tr("%1 edits").arg(actor));
        m_externalTurn = true;
    }
    if (m_externalTurn)
        m_externalIdle->start();
}

Policy ToolGateway::mode() const
{
    const int v = QSettings().value("oneshot/mode", int(Policy::Review)).toInt();
    return v >= 0 && v <= 2 ? Policy(v) : Policy::Review;
}

void ToolGateway::setMode(Policy mode)
{
    if (mode == this->mode())
        return;
    QSettings().setValue("oneshot/mode", int(mode));
    emit modeChanged(mode);
}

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

    // ⌘K: writes must stay inside the selection. Reads are never limited.
    if (tool.writes && inTurn() && !m_scope.isEmpty() && m_scopeChecker) {
        QString why;
        if (!m_scopeChecker(name, arguments, m_scope, &why))
            return fail(tr("Outside the selection (%1): %2 Tell the user what else would need to "
                           "change instead of doing it.")
                            .arg(m_scope.label, why));
    }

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

void ToolGateway::beginTurn(const QString &turnId,
                            const QString &actor,
                            Policy policy,
                            const QString &title,
                            const Scope &scope)
{
    if (inTurn())
        endTurn();
    m_externalTurn = false;
    // Starting a new turn settles whatever was still pending.
    if (!m_pendingTurn.isEmpty())
        acceptPending();
    m_turnId = turnId;
    m_turnActor = actor;
    m_policy = policy;
    m_turnTitle = title.isEmpty() ? tr("Oneshot agent turn") : title;
    m_scope = scope;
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
    m_scope = Scope();
    if (m_turnWrites == 0)
        return;
    if (m_policy == Policy::Review) {
        m_pendingTurn = turn;
        m_pendingActor = m_turnActor;
        m_pendingUndoIndex = MAIN.undoStack()->index();
        post(ActivityEvent::Pending,
             m_turnActor,
             QString(),
             {},
             tr("%n change(s) waiting for review", nullptr, m_turnWrites),
             turn);
        emit pendingChanged();
    } else {
        post(ActivityEvent::Committed,
             m_turnActor,
             QString(),
             {},
             tr("%n change(s) committed", nullptr, m_turnWrites),
             turn);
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
    post(ActivityEvent::Rejected,
         m_pendingActor,
         QString(),
         {},
         tr("Rejected and undone"),
         m_pendingTurn);
    m_pendingTurn.clear();
    emit pendingChanged();
    return true;
}

} // namespace Oneshot
