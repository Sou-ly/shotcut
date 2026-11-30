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
#include "settings.h"
#include "oneshot/agent/agentdock.h"
#include "oneshot/gateway/toolgateway.h"
#include "oneshot/tools/timelinetools.h"
#include "oneshot/ui/mediadock.h"
#include "oneshot/ui/theme.h"
#include "oneshot/ui/workspace.h"

#include <QAction>
#include <QApplication>
#include <QSettings>
#include <QMainWindow>
#include <QMenu>
#include <QTimer>

namespace Oneshot {

QDockWidget *install(QMainWindow *window, Shotcut::Mcp::McpServer *mcp)
{
    // Shotcut's "check for a new version" prompt is not ours to show.
    qApp->setProperty("noupgrade", true);
    // Compact tracks by default, once; the user's own resizing is kept after that.
    if (!QSettings().value("oneshot/compactTracks").toBool()) {
        Settings.setTimelineTrackHeight(30);
        QSettings().setValue("oneshot/compactTracks", true);
    }
    auto &gateway = ToolGateway::instance();
    registerTimelineTools(gateway);
    AgentDock::registerAgentTools();
    applyTheme();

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
    auto *media = new MediaDock(window);
    media->setMinimumWidth(240);
    window->addDockWidget(Qt::LeftDockWidgetArea, media);
    // MainWindow restores its saved layout after construction; apply the Oneshot layout
    // once the window is up, and offer it in the View menu to re-apply later.
    QTimer::singleShot(0, dock, [window, dock]() { applyWorkspace(window, dock); });
    if (auto *view = window->findChild<QMenu *>("menuView")) {
        auto *action = new QAction(QObject::tr("Oneshot Layout"), window);
        action->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_0));
        QObject::connect(action, &QAction::triggered, window, [window, dock]() { applyWorkspace(window, dock); });
        view->insertAction(view->actions().value(0), action);
    }
    // ONESHOT_SNAPSHOT=/path.png saves the window as an image after ONESHOT_SNAPSHOT_DELAY ms
    // (default 9000), for checking the layout without OS screen-recording permission.
    const QString snapshot = qEnvironmentVariable("ONESHOT_SNAPSHOT");
    if (!snapshot.isEmpty()) {
        const int delay = qEnvironmentVariableIntValue("ONESHOT_SNAPSHOT_DELAY");
        QTimer::singleShot(delay > 0 ? delay : 9000, window, [window, snapshot]() {
            LOG_INFO() << "Oneshot snapshot" << snapshot << window->grab().save(snapshot);
        });
    }
    return dock;
}

} // namespace Oneshot
