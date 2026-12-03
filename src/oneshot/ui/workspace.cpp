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

#include "workspace.h"

#include "oneshot/agent/agentdock.h"

#include "docks/timelinedock.h"
#include "models/multitrackmodel.h"
#include "oneshot/gateway/activitybus.h"
#include "oneshot/ui/theme.h"
#include "oneshot/ui/topbar.h"

#include <QQuickItem>
#include <QQuickWidget>

#include <QDockWidget>
#include <QMainWindow>
#include <QTimer>
#include <QToolBar>

namespace Oneshot {

namespace {

// A dock with this as its title bar shows no title: panels look like parts of one window.
QWidget *noTitle(QDockWidget *dock)
{
    auto *w = new QWidget(dock);
    w->setFixedHeight(0);
    return w;
}

QToolBar *topBarToolBar(QMainWindow *window)
{
    if (auto *existing = window->findChild<QToolBar *>("OneshotTopBarToolBar"))
        return existing;
    auto *bar = new QToolBar(QObject::tr("Oneshot"), window);
    bar->setObjectName("OneshotTopBarToolBar");
    bar->setMovable(false);
    bar->setFloatable(false);
    bar->setContentsMargins(0, 0, 0, 0);
    bar->setStyleSheet("QToolBar { border: 0; padding: 0; spacing: 0; }");
    auto *top = new TopBar(bar);
    QObject::connect(top, &TopBar::accountRequested, window, [window]() {
        if (auto *agent = window->findChild<AgentDock *>()) {
            agent->show();
            agent->raise();
            agent->showAccount();
        }
    });
    QObject::connect(top, &TopBar::exportRequested, window, [window]() {
        if (auto *encode = window->findChild<QDockWidget *>("EncodeDock")) {
            encode->setFloating(true);
            encode->resize(520, 680);
            encode->show();
            encode->raise();
        }
    });
    bar->addWidget(top);
    window->addToolBar(Qt::TopToolBarArea, bar);
    return bar;
}

// Timeline colours: Shotcut's yellow selected-track tint and teal clips → mockup tones.
void styleTimeline(QDockWidget *timeline)
{
    if (!timeline)
        return;
    for (auto *bar : timeline->findChildren<QToolBar *>())
        bar->setIconSize(QSize(16, 16));
    auto *view = timeline->findChild<QQuickWidget *>();
    if (!view || !view->rootObject())
        return;
    view->rootObject()->setProperty("selectedTrackColor", QColor(122, 167, 255, 26));
    view->rootObject()->setProperty("shotcutBlue", QColor("#2c4566"));
}

// The timeline takes only the height its tracks need, and zooms so the clips fill its width.
void fitTimeline(QMainWindow *window, QDockWidget *timeline)
{
    auto *view = timeline->findChild<QQuickWidget *>();
    auto *model = qobject_cast<TimelineDock *>(timeline)
                      ? static_cast<TimelineDock *>(timeline)->model()
                      : nullptr;
    if (!view || !view->rootObject() || !model)
        return;
    QMetaObject::invokeMethod(timeline, "zoomToFit");
    const int tracks = qMax(1, int(model->trackList().size()));
    const int trackHeight = qMax(30, view->rootObject()->property("shortestTrackHeight").toInt());
    int toolbar = 0;
    for (auto *bar : timeline->findChildren<QToolBar *>())
        toolbar = qMax(toolbar, bar->sizeHint().height());
    const int wanted = toolbar + 34 /* ruler */ + tracks * trackHeight + 16;
    window->resizeDocks({timeline},
                        {qBound(150, wanted, window->height() * 45 / 100)},
                        Qt::Vertical);
}

} // namespace

void applyWorkspace(QMainWindow *window, QDockWidget *agent)
{
    auto *media = window->findChild<QDockWidget *>("OneshotMediaDock");
    auto *timeline = window->findChild<QDockWidget *>("TimelineDock");
    auto *storyboard = window->findChild<QDockWidget *>("OneshotStoryboardDock");

    for (auto *bar : window->findChildren<QToolBar *>(Qt::FindDirectChildrenOnly))
        bar->setVisible(bar->objectName() == QLatin1String("OneshotTopBarToolBar"));
    topBarToolBar(window)->show();

    for (auto *dock : window->findChildren<QDockWidget *>()) {
        if (dock != media && dock != timeline && dock != agent && dock != storyboard
            && dock->parentWidget() == window)
            dock->hide();
    }

    // The timeline runs the full width under the side panels, as in the mockup.
    window->setCorner(Qt::BottomLeftCorner, Qt::BottomDockWidgetArea);
    window->setCorner(Qt::BottomRightCorner, Qt::BottomDockWidgetArea);

    struct Place
    {
        QDockWidget *dock;
        Qt::DockWidgetArea area;
    };
    for (const Place &p : {Place{media, Qt::LeftDockWidgetArea},
                           Place{agent, Qt::RightDockWidgetArea},
                           Place{timeline, Qt::BottomDockWidgetArea}}) {
        if (!p.dock)
            continue;
        p.dock->setFloating(false);
        window->addDockWidget(p.area, p.dock);
        if (!p.dock->titleBarWidget())
            p.dock->setTitleBarWidget(noTitle(p.dock));
        p.dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
        p.dock->show();
    }
    if (media && agent)
        window->resizeDocks({media, agent}, {240, 390}, Qt::Horizontal);
    if (timeline) {
        fitTimeline(window, timeline);
        // Refit after edits (debounced), so new tracks and clips stay in view.
        if (!timeline->property("oneshotFit").toBool()) {
            timeline->setProperty("oneshotFit", true);
            auto *debounce = new QTimer(timeline);
            debounce->setSingleShot(true);
            debounce->setInterval(200);
            QObject::connect(debounce, &QTimer::timeout, timeline, [window, timeline]() {
                fitTimeline(window, timeline);
            });
            QObject::connect(&ActivityBus::instance(),
                             &ActivityBus::posted,
                             debounce,
                             [debounce](const ActivityEvent &e) {
                                 if (e.phase == ActivityEvent::Applied)
                                     debounce->start();
                             });
        }
    }
    // The storyboard strip sits right above the timeline, only while there are shots.
    if (storyboard && timeline) {
        storyboard->setFloating(false);
        window->addDockWidget(Qt::BottomDockWidgetArea, storyboard);
        window->splitDockWidget(storyboard, timeline, Qt::Vertical);
        if (!storyboard->titleBarWidget())
            storyboard->setTitleBarWidget(noTitle(storyboard));
        storyboard->setFeatures(QDockWidget::NoDockWidgetFeatures);
        storyboard->setVisible(storyboard->property("hasShots").toBool());
        window->resizeDocks({storyboard}, {128}, Qt::Vertical);
    }
    if (agent)
        agent->raise();
    styleTimeline(timeline);
}

} // namespace Oneshot
