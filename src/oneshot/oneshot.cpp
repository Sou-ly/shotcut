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

#include "oneshot.h"

#include "Logger.h"
#include "mcp/mcpserver.h"
#include "oneshot/agent/agentdock.h"
#include "oneshot/gateway/toolgateway.h"
#include "oneshot/tools/timelinetools.h"

#include <QMainWindow>
#include <QTimer>

namespace Oneshot {

QDockWidget *install(QMainWindow *window, Shotcut::Mcp::McpServer *mcp)
{
    auto &gateway = ToolGateway::instance();
    registerTimelineTools(gateway);
    AgentDock::registerGenerationTool();

    // External agents (Claude Code, Cursor, ...) get the same tools over MCP, routed through
    // the gateway, so their edits are policy-checked, undoable and shown live like ours.
    if (mcp) {
        for (auto def : gateway.definitions(true)) {
            const QString name = def.name;
            def.name = QStringLiteral("oneshot_") + name;
            def.handler = [name](const QJsonObject &arguments) {
                return ToolGateway::instance().call(QStringLiteral("MCP client"), name, arguments);
            };
            mcp->registerTool(def);
        }
    }
    LOG_INFO() << "Oneshot installed:" << gateway.definitions(true).size() << "tools";
    auto *dock = new AgentDock(window);
    dock->setMinimumWidth(320);
    // MainWindow restores the saved layout after construction, which leaves a dock it
    // doesn't know hidden. Bring the agent panel up once the window is on screen.
    QTimer::singleShot(0, dock, [dock]() {
        dock->show();
        dock->raise();
    });
    return dock;
}

} // namespace Oneshot
