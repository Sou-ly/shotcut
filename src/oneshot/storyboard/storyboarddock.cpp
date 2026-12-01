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

#include "storyboarddock.h"

#include "Logger.h"
#include "docks/timelinedock.h"
#include "mainwindow.h"
#include "oneshot/gateway/toolgateway.h"
#include "oneshot/storyboard/storyboard.h"
#include "oneshot/ui/theme.h"
#include "qmltypes/qmlutilities.h"

#include <QJsonObject>
#include <QQmlContext>
#include <QQuickWidget>
#include <QTimer>

namespace Oneshot {

StoryboardDock::StoryboardDock(QWidget *parent)
    : QDockWidget(tr("Storyboard"), parent)
    , m_qview(new QQuickWidget(QmlUtilities::sharedEngine(), this))
{
    setObjectName("OneshotStoryboardDock");
    m_qview->setResizeMode(QQuickWidget::SizeRootObjectToView);
    m_qview->setClearColor(Theme::timeline);
    m_qview->quickWindow()->setPersistentSceneGraph(false);
    m_qview->rootContext()->setContextProperty("storyboardStrip", this);
    setWidget(m_qview);

    auto &sb = Storyboard::instance();
    connect(&sb, &Storyboard::changed, this, [this]() {
        const bool has = !Storyboard::instance().shots().isEmpty();
        if (has != m_hasShots) {
            m_hasShots = has;
            emit hasShotsChanged(has);
        }
        emit changed();
    });
    connect(&sb, &Storyboard::busyChanged, this, [this](const QString &shot, const QString &what) {
        if (what.isEmpty())
            m_busy.remove(shot);
        else
            m_busy.insert(shot, what);
        emit changed();
    });

    // Built inside MainWindow's constructor: touch MAIN and load QML one tick later.
    QTimer::singleShot(0, this, [this]() {
        // Selecting timeline clips takes the ⌘K focus away from the storyboard.
        if (auto *timeline = MAIN.timelineDock()) {
            connect(timeline, &TimelineDock::selectionChanged, this, [timeline]() {
                // Only the user's own clicks count; agent edits and layouts also select clips.
                auto &sb = Storyboard::instance();
                if (!timeline->selection().isEmpty() && !ToolGateway::instance().inTurn()
                    && !sb.isLayingOut())
                    sb.selectShot(QString());
            });
        }
        m_hasShots = !Storyboard::instance().shots().isEmpty();
        emit hasShotsChanged(m_hasShots);
        QDir dir = QmlUtilities::qmlDir();
        dir.cd("views");
        dir.cd("oneshot");
        m_qview->setSource(QUrl::fromLocalFile(dir.absoluteFilePath("storyboard.qml")));
        for (const auto &e : m_qview->errors())
            LOG_ERROR() << "storyboard.qml:" << e.toString();
    });
}

QVariantList StoryboardDock::cards() const
{
    QVariantList cards = Storyboard::instance().cards();
    for (auto &v : cards) {
        auto card = v.toMap();
        card["busy"] = m_busy.value(card.value("id").toString());
        v = card;
    }
    return cards;
}

QString StoryboardDock::selected() const
{
    return Storyboard::instance().selectedShot();
}

void StoryboardDock::select(const QString &shot)
{
    auto &sb = Storyboard::instance();
    sb.selectShot(sb.selectedShot() == shot ? QString() : shot);
    if (!sb.selectedShot().isEmpty() && MAIN.timelineDock())
        MAIN.timelineDock()->setSelection(); // one ⌘K target at a time
}

void StoryboardDock::run(const QString &tool, const QJsonObject &arguments)
{
    // Quick actions are the user's own calls: they apply directly (no review), and paid ones
    // still wait for the spend approval when over the threshold.
    QString error;
    ToolGateway::instance().call(tr("You"), tool, arguments, &error);
    if (!error.isEmpty())
        LOG_INFO() << "Storyboard action" << tool << "failed:" << error;
}

void StoryboardDock::keyframe(const QString &shot)
{
    run(QStringLiteral("generate_keyframe"), QJsonObject{{"shot", shot}, {"which", "start"}});
}

void StoryboardDock::generate(const QString &shot, const QString &quality)
{
    run(QStringLiteral("generate_shot"), QJsonObject{{"shot", shot}, {"quality", quality}});
}

void StoryboardDock::chooseTake(const QString &shot, int take)
{
    run(QStringLiteral("choose_take"), QJsonObject{{"shot", shot}, {"take", take}});
}

} // namespace Oneshot
