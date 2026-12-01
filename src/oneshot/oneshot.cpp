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
#include "oneshot/cloud/environment.h"
#include "oneshot/gateway/toolgateway.h"
#include "oneshot/storyboard/storyboard.h"
#include "oneshot/storyboard/storyboarddock.h"
#include "oneshot/tools/timelinetools.h"
#include "oneshot/ui/inlineedit.h"
#include "oneshot/ui/mediadock.h"
#include "oneshot/ui/theme.h"
#include "oneshot/ui/workspace.h"
#include "settings.h"

#include <QAction>
#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QFileInfo>
#include <QMainWindow>
#include <QMenu>
#include <QRandomGenerator>
#include <QSettings>
#include <QTimer>

namespace Oneshot {

namespace {
Shotcut::Mcp::McpServer *s_mcp = nullptr;
}

bool startMcp(Shotcut::Mcp::McpServer *mcp)
{
    s_mcp = mcp;
    QSettings settings;
    QByteArray token = settings.value("oneshot/mcpToken").toString().toLatin1();
    if (token.isEmpty()) {
        QByteArray random(24, 0);
        for (auto &b : random)
            b = char(QRandomGenerator::system()->bounded(256));
        token = random.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
        settings.setValue("oneshot/mcpToken", QString::fromLatin1(token));
    }
    Shotcut::Mcp::McpServer::setAuthToken(token);
    const int port = settings.value("oneshot/mcpPort", 47680).toInt();
    return mcp->listen(quint16(port)) || mcp->listen(0);
}

QString mcpEndpoint()
{
    return QStringLiteral("http://127.0.0.1:%1/mcp").arg(s_mcp ? s_mcp->boundPort() : 0);
}

QString mcpToken()
{
    return QString::fromLatin1(Shotcut::Mcp::McpServer::authToken());
}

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
    Storyboard::instance().registerTools(gateway);
    applyTheme();

    // External agents (Claude Code, Cursor, ...) get the same tools over MCP, routed through
    // the gateway, so their edits are policy-checked, undoable and shown live like ours.
    if (mcp) {
        for (auto def : gateway.definitions(true)) {
            const QString name = def.name;
            def.name = QStringLiteral("oneshot_") + name;
            def.handler = [name](const QJsonObject &arguments) {
                auto &g = ToolGateway::instance();
                // Inside a turn (e.g. the dev Claude Code agent), calls carry that turn's name.
                const QString actor = g.inTurn() ? g.turnActor() : QObject::tr("External agent");
                // A burst of edits from an external agent is one turn: one undo step,
                // reviewable like the built-in agent's, and refused in Ask mode.
                if (g.isWriteTool(name))
                    g.touchExternalTurn(actor);
                return g.call(actor, name, arguments);
            };
            mcp->registerTool(def);
        }
    }
    LOG_INFO() << "Oneshot installed:" << gateway.definitions(true).size() << "tools";
    auto *dock = new AgentDock(window);
    dock->setMinimumWidth(320);
    auto *storyboardDock = new StoryboardDock(window);
    window->addDockWidget(Qt::BottomDockWidgetArea, storyboardDock);
    storyboardDock->hide();
    QObject::connect(storyboardDock,
                     &StoryboardDock::hasShotsChanged,
                     storyboardDock,
                     [window, storyboardDock](bool has) {
                         storyboardDock->setProperty("hasShots", has);
                         storyboardDock->setVisible(has);
                         if (has)
                             window->resizeDocks({storyboardDock}, {128}, Qt::Vertical);
                     });
    auto *media = new MediaDock(window);
    media->setMinimumWidth(240);
    window->addDockWidget(Qt::LeftDockWidgetArea, media);
    // MainWindow restores its saved layout after construction; apply the Oneshot layout
    // once the window is up, and offer it in the View menu to re-apply later.
    QTimer::singleShot(0, dock, [window, dock]() { applyWorkspace(window, dock); });
    // ⌘K / Ctrl+K: the inline edit box, limited to the selection.
    auto *inlineEdit = new InlineEdit(dock, window);
    auto *inlineAction = new QAction(QObject::tr("Edit Selection with AI"), window);
    inlineAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_K));
    inlineAction->setShortcutContext(Qt::ApplicationShortcut);
    QObject::connect(inlineAction, &QAction::triggered, window, [window, inlineEdit]() {
        auto *timelineDock = window->findChild<QDockWidget *>("TimelineDock");
        QPoint anchor = QCursor::pos();
        if (timelineDock && !timelineDock->rect().contains(timelineDock->mapFromGlobal(anchor)))
            anchor = timelineDock->mapToGlobal(QPoint(timelineDock->width() / 2, 0));
        // A selected storyboard shot is the ⌘K target; otherwise the timeline selection.
        Scope scope;
        const QString shotId = Storyboard::instance().selectedShot();
        const Shot *shot = shotId.isEmpty() ? nullptr : Storyboard::instance().shot(shotId);
        if (shot) {
            scope.shot = shot->id;
            scope.label = QObject::tr("Shot %1 · %2").arg(shot->id.mid(1), shot->title);
        } else {
            scope = selectionScope();
        }
        inlineEdit->open(scope, anchor);
    });
    window->addAction(inlineAction);
    // ONESHOT_INLINE_AUTORUN="prompt" (+ ONESHOT_INLINE_SELECT="track:clip"): select a clip and
    // run one ⌘K edit after startup, for scripted tests.
    const QString inlineAutorun = Environment::devTools()
                                      ? qEnvironmentVariable("ONESHOT_INLINE_AUTORUN")
                                      : QString();
    if (!inlineAutorun.isEmpty()) {
        QTimer::singleShot(qEnvironmentVariableIntValue("ONESHOT_INLINE_DELAY") > 0
                               ? qEnvironmentVariableIntValue("ONESHOT_INLINE_DELAY")
                               : 9000,
                           window,
                           [inlineAction, inlineEdit, inlineAutorun]() {
                               const QStringList sel
                                   = qEnvironmentVariable("ONESHOT_INLINE_SELECT").split(':');
                               if (sel.size() == 2 && sel[0] == QLatin1String("shot"))
                                   Storyboard::instance().selectShot(sel[1]);
                               else if (sel.size() == 2)
                                   selectClip(sel[0].toInt(), sel[1].toInt());
                               inlineAction->trigger();
                               inlineEdit->submit(inlineAutorun);
                           });
    }

    if (auto *view = window->findChild<QMenu *>("menuView")) {
        view->insertAction(view->actions().value(0), inlineAction);
        auto *action = new QAction(QObject::tr("Oneshot Layout"), window);
        action->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_0));
        QObject::connect(action, &QAction::triggered, window, [window, dock]() {
            applyWorkspace(window, dock);
        });
        view->insertAction(view->actions().value(0), action);
    }
    // ONESHOT_SNAPSHOT=/path.png saves the window as an image after ONESHOT_SNAPSHOT_DELAY ms
    // (default 9000), for checking the layout without OS screen-recording permission.
    const QString snapshot = Environment::devTools() ? qEnvironmentVariable("ONESHOT_SNAPSHOT")
                                                     : QString();
    if (!snapshot.isEmpty()) {
        const int delay = qEnvironmentVariableIntValue("ONESHOT_SNAPSHOT_DELAY");
        QTimer::singleShot(delay > 0 ? delay : 9000, window, [window, snapshot]() {
            // Floating Oneshot windows (the ⌘K box) are saved next to it as <name>-inline.png.
            if (auto *box = window->findChild<QWidget *>("OneshotInlineEdit");
                box && box->isVisible())
                box->grab().save(QString(snapshot).replace(".png", "-inline.png"));
            LOG_INFO() << "Oneshot snapshot" << snapshot << window->grab().save(snapshot);
        });
    }
    return dock;
}

void useBundledMlt(const char *argv0)
{
    // Called before QApplication exists, so work from argv[0] with plain QDir.
    QDir dir = QFileInfo(QString::fromLocal8Bit(argv0))
                   .absoluteDir(); // Contents/MacOS or the .exe folder
#ifdef Q_OS_MAC
    const QString plugins = dir.absoluteFilePath("../PlugIns/mlt");
    const QString data = dir.absoluteFilePath("../Resources/mlt");
    const QString frei0r = dir.absoluteFilePath("../PlugIns/frei0r-1");
#else
    const QString plugins = dir.absoluteFilePath("lib/mlt");
    const QString data = dir.absoluteFilePath("share/mlt");
    const QString frei0r = dir.absoluteFilePath("lib/frei0r-1");
#endif
    auto set = [](const char *name, const QString &path) {
        if (!qEnvironmentVariableIsSet(name) && QFileInfo(path).isDir())
            qputenv(name, QDir::cleanPath(path).toLocal8Bit());
    };
    set("MLT_REPOSITORY", plugins);
    set("MLT_DATA", data);
    set("MLT_PROFILES_PATH", data + "/profiles");
    set("MLT_PRESETS_PATH", data + "/presets");
    set("FREI0R_PATH", frei0r);
}

} // namespace Oneshot
