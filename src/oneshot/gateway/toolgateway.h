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

#ifndef ONESHOT_TOOLGATEWAY_H
#define ONESHOT_TOOLGATEWAY_H

#include "mcp/tooldefinition.h"
#include "oneshot/gateway/activitybus.h"

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QObject>

#include <functional>

class QTimer;

namespace Oneshot {

// Ask: read tools only. Review: writes apply live but stay pending until accepted or
// rejected. Oneshot: writes apply and commit straight away (YOLO); undo still works.
enum class Policy { Ask, Review, Oneshot };

// What a turn may change (⌘K): tracks plus a timeline range in seconds, or one storyboard
// shot. Reading is never limited. Empty = the whole project.
struct Scope
{
    QList<int> tracks;
    double start = -1; // seconds; -1 = no limit
    double end = -1;
    QString shot;  // storyboard shot id, when the selection is a shot
    QString label; // "V1 · take_3.mp4 · 0:12–0:19", for messages and the UI
    bool isEmpty() const { return tracks.isEmpty() && start < 0 && shot.isEmpty(); }
};

// Says whether a tool call stays inside a scope; tools that know the timeline provide it.
using ScopeChecker = std::function<
    bool(const QString &tool, const QJsonObject &arguments, const Scope &scope, QString *why)>;

// A tool the gateway can run. `writes` marks tools that change the project.
struct GatewayTool
{
    Shotcut::Mcp::ToolDefinition definition; // name, description, JSON schema, handler
    bool writes = false;
};

// The single entry point for every agent action on the project, whether it comes from
// the in-app agent panel or an external MCP client. For each call it:
//   1. checks the policy (no writes in Ask),
//   2. posts an `intent` event with the targets named in the arguments,
//   3. runs the handler (which pushes ordinary QUndoCommands),
//   4. posts `applied` (or `failed`) with the targets the handler reports.
// A turn groups calls into one undo macro, so a whole agent turn is one Ctrl+Z.
class ToolGateway : public QObject
{
    Q_OBJECT

public:
    static ToolGateway &instance();

    void registerTool(const GatewayTool &tool);
    bool hasTool(const QString &name) const;
    bool isWriteTool(const QString &name) const;
    // Tool definitions to offer a model. Ask mode passes includeWrites = false.
    QList<Shotcut::Mcp::ToolDefinition> definitions(bool includeWrites) const;

    // Runs a tool. On failure returns {"error": "..."} and sets *error.
    QJsonObject call(const QString &actor,
                     const QString &name,
                     const QJsonObject &arguments,
                     QString *error = nullptr);

    // Turns. Calls made between beginTurn() and endTurn() share one undo step. A scope limits
    // what the turn's writes may touch (⌘K).
    void beginTurn(const QString &turnId,
                   const QString &actor,
                   Policy policy,
                   const QString &title,
                   const Scope &scope = {});
    Scope scope() const { return m_scope; }
    void setScopeChecker(ScopeChecker checker) { m_scopeChecker = std::move(checker); }
    void endTurn();
    bool inTurn() const { return !m_turnId.isEmpty(); }
    QString turnActor() const { return m_turnActor; }
    Policy policy() const { return m_policy; }

    // External agents (over MCP) get turns too: the first write opens one and it closes
    // after a few seconds without further writes.
    void touchExternalTurn(const QString &actor);

    // The mode the user picked (top bar and agent panel share it). Saved in settings.
    Policy mode() const;
    void setMode(Policy mode);

    // Review mode: the last finished turn that changed something, if it is still pending.
    QString pendingTurn() const { return m_pendingTurn; }
    void acceptPending();
    // Undoes the pending turn. Only possible while it is still the newest undo step.
    bool rejectPending(QString *error = nullptr);

signals:
    void pendingChanged();
    void modeChanged(Oneshot::Policy mode);

private:
    explicit ToolGateway(QObject *parent = nullptr);
    void post(ActivityEvent::Phase phase,
              const QString &actor,
              const QString &tool,
              const QJsonArray &targets,
              const QString &summary,
              const QString &turn);

    QMap<QString, GatewayTool> m_tools;
    QString m_turnId;
    QString m_turnActor;
    QString m_turnTitle;
    Scope m_scope;
    ScopeChecker m_scopeChecker;
    Policy m_policy = Policy::Oneshot;
    bool m_macroOpen = false;
    int m_turnWrites = 0;
    QTimer *m_externalIdle = nullptr;
    bool m_externalTurn = false;
    int m_externalTurns = 0;
    QString m_pendingTurn;
    QString m_pendingActor;
    int m_pendingUndoIndex = -1;
};

// Best-effort targets from tool arguments, e.g. {"track":0,"clip":2} → a clip target.
QJsonArray targetsFromArguments(const QJsonObject &arguments);

} // namespace Oneshot

#endif // ONESHOT_TOOLGATEWAY_H
