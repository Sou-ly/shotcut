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

#include "mediadock.h"

#include "Logger.h"
#include "docks/timelinedock.h"
#include "mainwindow.h"
#include "mltcontroller.h"
#include "models/multitrackmodel.h"
#include "oneshot/cloud/oneshotapi.h"
#include "oneshot/gateway/activitybus.h"
#include "oneshot/gateway/toolgateway.h"
#include "oneshot/ui/theme.h"
#include "qmltypes/qmlutilities.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QImage>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonObject>
#include <QQmlContext>
#include <QQuickWidget>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

namespace Oneshot {

namespace {

const QStringList kMediaSuffixes{"mp4", "mov", "m4v", "mkv", "webm", "avi", "mxf", "mts",
                                 "wav", "mp3", "aac", "m4a", "flac", "ogg", "opus",
                                 "png", "jpg", "jpeg", "webp", "gif", "tif", "tiff", "bmp"};

QString kindOf(const QString &path)
{
    const QString s = QFileInfo(path).suffix().toLower();
    if (QStringList{"wav", "mp3", "aac", "m4a", "flac", "ogg", "opus"}.contains(s))
        return QStringLiteral("audio");
    if (QStringList{"png", "jpg", "jpeg", "webp", "gif", "tif", "tiff", "bmp"}.contains(s))
        return QStringLiteral("image");
    return QStringLiteral("video");
}

QString clock(double seconds)
{
    const int s = int(seconds + 0.5);
    return QStringLiteral("%1:%2").arg(s / 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
}

QStringList mediaIn(const QString &dir)
{
    QStringList out;
    const auto entries = QDir(dir).entryInfoList(QDir::Files, QDir::Time);
    for (const auto &fi : entries) {
        if (kMediaSuffixes.contains(fi.suffix().toLower()))
            out << fi.absoluteFilePath();
    }
    return out;
}

} // namespace

QString MediaDock::projectDir()
{
    const QString project = MAIN.fileName();
    if (!project.isEmpty())
        return QFileInfo(project).absolutePath();
    return QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + QStringLiteral("/Oneshot");
}

MediaDock::MediaDock(QWidget *parent)
    : QDockWidget(tr("Media"), parent)
    , m_qview(new QQuickWidget(QmlUtilities::sharedEngine(), this))
    , m_debounce(new QTimer(this))
{
    setObjectName("OneshotMediaDock");
    m_qview->setResizeMode(QQuickWidget::SizeRootObjectToView);
    m_qview->setClearColor(Theme::panel);
    m_qview->quickWindow()->setPersistentSceneGraph(false);
    m_qview->rootContext()->setContextProperty("mediaPanel", this);
    setWidget(m_qview);

    m_debounce->setSingleShot(true);
    m_debounce->setInterval(250);
    connect(m_debounce, &QTimer::timeout, this, &MediaDock::refresh);
    auto poke = [this]() { m_debounce->start(); };
    connect(&ActivityBus::instance(), &ActivityBus::posted, this, poke);
    auto &api = OneshotApi::instance();
    connect(&api, &OneshotApi::generationProgress, this, [this](const QString &key, const QString &status, double progress) {
        auto job = m_jobs.value(key);
        job["status"] = status;
        job["progress"] = progress;
        m_jobs.insert(key, job);
        m_debounce->start();
    });
    connect(&api, &OneshotApi::generationReady, this, [this](const QString &key) {
        m_jobs.remove(key);
        m_debounce->start();
    });
    connect(&api, &OneshotApi::generationFailed, this, [this](const QString &key) {
        m_jobs.remove(key);
        m_debounce->start();
    });
    // Files appear in generated/ and references/ from outside too (Finder, other tools).
    auto *poll = new QTimer(this);
    poll->setInterval(3000);
    connect(poll, &QTimer::timeout, this, poke);
    poll->start();

    // Built inside MainWindow's constructor: load QML and read MAIN one tick later.
    QTimer::singleShot(0, this, [this]() {
        if (auto *timeline = MAIN.timelineDock())
            connect(timeline->model(), &MultitrackModel::modified, this, [this]() { m_debounce->start(); });
        refresh();
        QDir dir = QmlUtilities::qmlDir();
        dir.cd("views");
        dir.cd("oneshot");
        m_qview->setSource(QUrl::fromLocalFile(dir.absoluteFilePath("media.qml")));
        for (const auto &e : m_qview->errors())
            LOG_ERROR() << "media.qml:" << e.toString();
    });
}

double MediaDock::durationOf(const QString &path)
{
    if (m_durations.contains(path))
        return m_durations.value(path);
    double seconds = 0;
    if (kindOf(path) != QLatin1String("image")) {
        Mlt::Producer p(MLT.profile(), path.toUtf8().constData());
        if (p.is_valid())
            seconds = p.get_length() / qMax(1.0, MLT.profile().fps());
    }
    m_durations.insert(path, seconds);
    return seconds;
}

// A small frame from each file, cached on disk (QML loads it like any image).
QString MediaDock::thumbnailFor(const QString &path)
{
    const QString kind = kindOf(path);
    if (kind == QLatin1String("audio"))
        return QString();
    const QFileInfo fi(path);
    const QByteArray key = QCryptographicHash::hash((path + fi.lastModified().toString(Qt::ISODate)).toUtf8(),
                                                    QCryptographicHash::Sha1).toHex();
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/oneshot-thumbs";
    const QString out = dir + "/" + QString::fromLatin1(key) + ".png";
    if (!QFileInfo::exists(out)) {
        QDir().mkpath(dir);
        QImage image;
        if (kind == QLatin1String("image")) {
            image = QImage(path).scaled(160, 90, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        } else {
            Mlt::Producer p(MLT.profile(), path.toUtf8().constData());
            if (p.is_valid())
                image = MLT.image(p, qMin(p.get_length() - 1, int(MLT.profile().fps())), 160, 90);
        }
        if (image.isNull() || !image.save(out))
            return QString();
    }
    return QUrl::fromLocalFile(out).toString();
}

QVariantMap MediaDock::item(const QString &path, const QString &note, bool ai)
{
    const QString kind = kindOf(path);
    const double seconds = durationOf(path);
    QString detail = kind == QLatin1String("image") ? tr("still") : clock(seconds);
    if (!note.isEmpty())
        detail += QStringLiteral(" · ") + note;
    return QVariantMap{{"path", path},
                       {"url", QUrl::fromLocalFile(path).toString()},
                       {"name", QFileInfo(path).fileName()},
                       {"kind", kind},
                       {"detail", detail},
                       {"seconds", seconds},
                       {"thumb", thumbnailFor(path)},
                       {"ai", ai}};
}

void MediaDock::refresh()
{
    // Files on the timeline, in timeline order.
    QStringList onTimeline;
    if (auto *timeline = MAIN.timelineDock()) {
        auto *model = timeline->model();
        for (int t = 0; model->tractor() && t < model->trackList().size(); ++t) {
            std::unique_ptr<Mlt::Producer> track(model->tractor()->track(model->trackList().at(t).mlt_index));
            if (!track || !track->is_valid())
                continue;
            Mlt::Playlist playlist(*track);
            for (int c = 0; c < playlist.count(); ++c) {
                if (playlist.is_blank(c))
                    continue;
                std::unique_ptr<Mlt::ClipInfo> info(playlist.clip_info(c));
                const QString r = QString::fromUtf8(info && info->resource ? info->resource : "");
                if (QFileInfo(r).isAbsolute() && QFileInfo::exists(r) && !onTimeline.contains(r))
                    onTimeline << r;
            }
        }
    }
    const QString base = projectDir();
    const QStringList generatedFiles = mediaIn(base + "/generated");
    const QStringList referenceFiles = mediaIn(base + "/references");

    m_media.clear();
    double total = 0;
    QSet<QString> seen;
    for (const auto &p : onTimeline + m_imported) {
        if (seen.contains(p))
            continue;
        seen.insert(p);
        const bool ai = generatedFiles.contains(p);
        m_media.append(item(p, onTimeline.contains(p) ? tr("on timeline") : tr("imported"), ai));
        total += durationOf(p);
    }
    m_references.clear();
    for (const auto &p : referenceFiles)
        m_references.append(item(p, QString(), false));
    m_generated.clear();
    for (auto it = m_jobs.cbegin(); it != m_jobs.cend(); ++it) {
        const auto job = it.value();
        m_generated.append(QVariantMap{{"path", QString()},
                                       {"name", job.value("status").toString() == QLatin1String("running") ? tr("generating") : tr("queued")},
                                       {"kind", "pending"},
                                       {"detail", QStringLiteral("%1 · %2%").arg(job.value("status").toString()).arg(int(job.value("progress").toDouble() * 100))},
                                       {"ai", true},
                                       {"pending", true}});
    }
    for (const auto &p : generatedFiles)
        m_generated.append(item(p, onTimeline.contains(p) ? tr("on timeline") : QString(), true));

    m_footer = tr("%n file(s) · %1", nullptr, m_media.size()).arg(clock(total));
    emit changed();
}

void MediaDock::preview(const QString &path)
{
    if (!path.isEmpty())
        MAIN.open(path);
}

void MediaDock::addToTimeline(const QString &path)
{
    if (path.isEmpty())
        return;
    ToolGateway::instance().call(tr("You"), QStringLiteral("add_clip"), QJsonObject{{"path", path}});
}

void MediaDock::importFiles()
{
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Import media"),
                                                            QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
    for (const auto &f : files) {
        if (!m_imported.contains(f))
            m_imported << f;
    }
    refresh();
}

void MediaDock::reveal(const QString &path)
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
}

} // namespace Oneshot
