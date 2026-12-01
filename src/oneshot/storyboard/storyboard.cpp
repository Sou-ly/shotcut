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

#include "storyboard.h"

#include "Logger.h"
#include "commands/timelinecommands.h"
#include "docks/timelinedock.h"
#include "mainwindow.h"
#include "mltcontroller.h"
#include "models/multitrackmodel.h"
#include "oneshot/cloud/oneshotapi.h"
#include "oneshot/gateway/activitybus.h"
#include "oneshot/gateway/spendgate.h"
#include "oneshot/gateway/toolgateway.h"
#include "oneshot/tools/timelinetools.h"
#include "oneshot/ui/mediadock.h"
#include "oneshot/ui/thumbnails.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTimer>
#include <QUndoStack>

#include <cmath>
#include <memory>

namespace Oneshot {

namespace {

const char *kTag = "oneshot:shot";
const char *kTrackName = "Storyboard";

QJsonObject err(const QString &message)
{
    return QJsonObject{{"error", message}};
}

QString generatedDir()
{
    return MediaDock::projectDir() + QStringLiteral("/generated");
}

QString actor()
{
    auto &g = ToolGateway::instance();
    return g.inTurn() ? g.turnActor() : QObject::tr("Storyboard");
}

// Uploads a reference and waits (the UI stays live). State is shared, so a late reply after
// the timeout is harmless.
QString uploadAndWait(const QString &path, QString *error)
{
    struct Wait
    {
        QString id, error;
        bool done = false;
        QEventLoop loop;
    };
    auto wait = std::make_shared<Wait>();
    OneshotApi::instance().upload(path, [wait](const QString &id, const QString &e) {
        wait->id = id;
        wait->error = e;
        wait->done = true;
        wait->loop.quit();
    });
    QTimer::singleShot(120000, &wait->loop, &QEventLoop::quit);
    if (!wait->done)
        wait->loop.exec();
    if (error)
        *error = wait->done ? wait->error : QObject::tr("Upload timed out.");
    return wait->done ? wait->id : QString();
}

// Runs `onReady(path)` when generation `key` finishes, or posts a failed activity event.
void whenGenerated(const QString &key,
                   const QString &what,
                   std::function<void(const QString &)> onReady)
{
    auto &api = OneshotApi::instance();
    auto *ctx = new QObject(&api);
    QObject::connect(&api,
                     &OneshotApi::generationReady,
                     ctx,
                     [ctx, key, onReady](const QString &k, const QString &path, const QJsonObject &) {
                         if (k != key)
                             return;
                         onReady(path);
                         ctx->deleteLater();
                     });
    QObject::connect(&api,
                     &OneshotApi::generationFailed,
                     ctx,
                     [ctx, key, what](const QString &k, const QString &message) {
                         if (k != key)
                             return;
                         ActivityEvent e;
                         e.phase = ActivityEvent::Failed;
                         e.actor = QObject::tr("Storyboard");
                         e.tool = what;
                         e.summary = message;
                         ActivityBus::instance().post(e);
                         ctx->deleteLater();
                     });
}

} // namespace

// ------------------------------------------------------------------ Shot

QString Shot::status() const
{
    if (chosenTake >= 0
        && takes.at(chosenTake).toObject().value("quality").toString() == QLatin1String("final"))
        return QStringLiteral("final");
    if (!takes.isEmpty())
        return QStringLiteral("drafted");
    if (!keyframeStart.isEmpty())
        return QStringLiteral("keyframed");
    return QStringLiteral("planned");
}

QJsonObject Shot::toJson() const
{
    return QJsonObject{{"id", id},
                       {"title", title},
                       {"prompt", prompt},
                       {"duration", duration},
                       {"keyframeStart", keyframeStart},
                       {"keyframeEnd", keyframeEnd},
                       {"reference", reference},
                       {"takes", takes},
                       {"chosenTake", chosenTake}};
}

Shot Shot::fromJson(const QJsonObject &o)
{
    Shot s;
    s.id = o.value("id").toString();
    s.title = o.value("title").toString();
    s.prompt = o.value("prompt").toString();
    s.duration = o.value("duration").toDouble(4);
    s.keyframeStart = o.value("keyframeStart").toString();
    s.keyframeEnd = o.value("keyframeEnd").toString();
    s.reference = o.value("reference").toString();
    s.takes = o.value("takes").toArray();
    s.chosenTake = o.value("chosenTake").toInt(-1);
    return s;
}

// ------------------------------------------------------------------ Storyboard

Storyboard &Storyboard::instance()
{
    static Storyboard storyboard;
    return storyboard;
}

Storyboard::Storyboard(QObject *parent)
    : QObject(parent)
{}

QString Storyboard::filePath() const
{
    return MediaDock::projectDir() + QStringLiteral("/.oneshot/storyboard.json");
}

void Storyboard::ensureLoaded()
{
    const QString path = filePath();
    if (path == m_loadedFrom)
        return;
    m_loadedFrom = path;
    m_shots.clear();
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        for (const auto &v : QJsonDocument::fromJson(f.readAll()).object().value("shots").toArray())
            m_shots.append(Shot::fromJson(v.toObject()));
    }
    emit changed();
}

void Storyboard::save()
{
    QDir().mkpath(QFileInfo(filePath()).absolutePath());
    QJsonArray shots;
    for (const auto &s : m_shots)
        shots.append(s.toJson());
    QFile f(filePath());
    if (f.open(QIODevice::WriteOnly))
        f.write(QJsonDocument(QJsonObject{{"version", 1}, {"shots", shots}}).toJson());
    emit changed();
}

QList<Shot> Storyboard::shots()
{
    ensureLoaded();
    return m_shots;
}

Shot *Storyboard::find(const QString &id)
{
    ensureLoaded();
    for (auto &s : m_shots) {
        if (s.id == id)
            return &s;
    }
    return nullptr;
}

const Shot *Storyboard::shot(const QString &id)
{
    return find(id);
}

void Storyboard::selectShot(const QString &id)
{
    if (m_selected == id)
        return;
    m_selected = id;
    emit changed();
}

QJsonArray Storyboard::summary()
{
    QJsonArray out;
    double start = 0;
    for (const auto &s : shots()) {
        out.append(QJsonObject{{"shot", s.id},
                               {"title", s.title},
                               {"start", start},
                               {"duration", s.duration},
                               {"status", s.status()},
                               {"has_end_keyframe", !s.keyframeEnd.isEmpty()},
                               {"has_reference", !s.reference.isEmpty()},
                               {"takes", s.takes.size()},
                               {"chosen_take", s.chosenTake}});
        start += s.duration;
    }
    return out;
}

QVariantList Storyboard::cards()
{
    QVariantList out;
    int n = 0;
    for (const auto &s : shots()) {
        QString thumb;
        if (s.chosenTake >= 0)
            thumb = thumbnailUrl(s.takes.at(s.chosenTake).toObject().value("path").toString());
        if (thumb.isEmpty() && !s.keyframeStart.isEmpty())
            thumb = thumbnailUrl(s.keyframeStart);
        out.append(QVariantMap{{"id", s.id},
                               {"number", ++n},
                               {"title", s.title},
                               {"prompt", s.prompt},
                               {"duration", s.duration},
                               {"status", s.status()},
                               {"thumb", thumb},
                               {"takes", s.takes.size()},
                               {"chosen", s.chosenTake},
                               {"hasReference", !s.reference.isEmpty()},
                               {"hasEnd", !s.keyframeEnd.isEmpty()},
                               {"selected", s.id == m_selected}});
    }
    return out;
}

QString Storyboard::clipXmlFor(const Shot &s) const
{
    const QPair<QString, QString> tag{QString::fromLatin1(kTag), s.id};
    if (s.chosenTake >= 0) {
        const QString path = s.takes.at(s.chosenTake).toObject().value("path").toString();
        QString xml = mediaClipXml(path, s.duration, tag);
        if (xml.isEmpty()) // a take shorter than the shot: use all of it
            xml = mediaClipXml(path, 0, tag);
        if (!xml.isEmpty())
            return xml;
    }
    if (!s.keyframeStart.isEmpty()) {
        const QString xml = mediaClipXml(s.keyframeStart, s.duration, tag);
        if (!xml.isEmpty())
            return xml;
    }
    return textCardXml(s.title.isEmpty() ? s.id : s.title,
                       s.duration,
                       QStringLiteral("middle"),
                       QStringLiteral("#ff1c212b"),
                       tag);
}

void Storyboard::layout(const QString &why)
{
    auto *model = MAIN.timelineDock()->model();
    auto *stack = MAIN.undoStack();
    m_layingOut = true;
    stack->beginMacro(tr("Storyboard: %1").arg(why));
    const int track = namedVideoTrack(QString::fromLatin1(kTrackName));
    if (track >= 0) {
        // Take out the shots' current clips (last first, so indexes stay valid) ...
        std::unique_ptr<Mlt::Producer> t(
            model->tractor()->track(model->trackList().at(track).mlt_index));
        Mlt::Playlist playlist(*t);
        for (int c = playlist.count() - 1; c >= 0; --c) {
            std::unique_ptr<Mlt::ClipInfo> info(playlist.clip_info(c));
            const bool tagged = info
                                && ((info->producer && info->producer->get(kTag))
                                    || (info->cut && info->cut->get(kTag)));
            if (tagged)
                stack->push(new Timeline::LiftCommand(*model, track, c));
        }
        // ... and put every shot back at its place in story order.
        const double fps = MLT.profile().fps() > 0 ? MLT.profile().fps() : 25.0;
        double at = 0;
        for (const auto &s : m_shots) {
            const QString xml = clipXmlFor(s);
            if (!xml.isEmpty())
                stack->push(new Timeline::OverwriteCommand(*model,
                                                           track,
                                                           int(std::lround(at * fps)),
                                                           xml,
                                                           false));
            at += s.duration;
        }
    }
    stack->endMacro();
    refreshTimelineView();
    m_layingOut = false;
}

// ------------------------------------------------------------------ tools

void Storyboard::registerTools(ToolGateway &gateway)
{
    auto add = [&gateway](const QString &name,
                          const QString &description,
                          const QJsonObject &properties,
                          const QStringList &required,
                          Shotcut::Mcp::ToolDefinition::Handler handler) {
        GatewayTool t;
        t.writes = true;
        t.definition.name = name;
        t.definition.description = description;
        t.definition.parameters = QJsonObject{{"type", "object"},
                                              {"properties", properties},
                                              {"required", QJsonArray::fromStringList(required)}};
        t.definition.handler = std::move(handler);
        gateway.registerTool(t);
    };
    const QJsonObject shotArg{{"type", "string"},
                              {"description",
                               "Shot id, e.g. s2 (see storyboard in the project map)."}};

    add("create_storyboard",
        "Plan a generated sequence as shots before spending on video (the cheap first step: "
        "text only). Replaces the current storyboard. Each shot appears on the Storyboard track "
        "as a title card at its time. Then make keyframes, then drafts.",
        QJsonObject{
            {"shots",
             QJsonObject{
                 {"type", "array"},
                 {"items",
                  QJsonObject{
                      {"type", "object"},
                      {"properties",
                       QJsonObject{{"title", QJsonObject{{"type", "string"}}},
                                   {"prompt",
                                    QJsonObject{{"type", "string"},
                                                {"description",
                                                 "What happens, how it looks, the camera."}}},
                                   {"duration_seconds", QJsonObject{{"type", "number"}}}}},
                      {"required", QJsonArray{"title", "prompt", "duration_seconds"}}}}}}},
        {"shots"},
        [this](const QJsonObject &a) -> QJsonObject {
            ensureLoaded();
            QList<Shot> shots;
            int n = 0;
            for (const auto &v : a.value("shots").toArray()) {
                const QJsonObject o = v.toObject();
                Shot s;
                s.id = QStringLiteral("s%1").arg(++n);
                s.title = o.value("title").toString().left(80);
                s.prompt = o.value("prompt").toString();
                s.duration = qBound(0.5, o.value("duration_seconds").toDouble(4), 60.0);
                shots.append(s);
            }
            if (shots.isEmpty())
                return err(QStringLiteral("Give at least one shot."));
            m_shots = shots;
            m_selected.clear();
            save();
            layout(tr("plan %n shot(s)", nullptr, int(shots.size())));
            return QJsonObject{{"ok", true}, {"storyboard", summary()}};
        });

    add("update_shot",
        "Change a shot's title, prompt or duration. Later shots move to keep the story in order.",
        QJsonObject{{"shot", shotArg},
                    {"title", QJsonObject{{"type", "string"}}},
                    {"prompt", QJsonObject{{"type", "string"}}},
                    {"duration_seconds", QJsonObject{{"type", "number"}}}},
        {"shot"},
        [this](const QJsonObject &a) -> QJsonObject {
            Shot *s = find(a.value("shot").toString());
            if (!s)
                return err(QStringLiteral("No shot %1.").arg(a.value("shot").toString()));
            if (a.contains("title"))
                s->title = a.value("title").toString().left(80);
            if (a.contains("prompt"))
                s->prompt = a.value("prompt").toString();
            if (a.contains("duration_seconds"))
                s->duration = qBound(0.5, a.value("duration_seconds").toDouble(), 60.0);
            save();
            layout(tr("update %1").arg(s->id));
            return QJsonObject{{"ok", true}};
        });

    add("generate_keyframe",
        "Generate a still for a shot (cheap): its first frame (`start`) or last frame (`end`). The "
        "first frame replaces the title card, which turns the storyboard into an animatic. "
        "Regenerate freely until it looks right, before any video.",
        QJsonObject{{"shot", shotArg},
                    {"which", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"start", "end"}}}},
                    {"prompt",
                     QJsonObject{{"type", "string"},
                                 {"description", "Extra direction for this frame. Optional."}}}},
        {"shot"},
        [this](const QJsonObject &a) -> QJsonObject {
            Shot *s = find(a.value("shot").toString());
            if (!s)
                return err(QStringLiteral("No shot %1.").arg(a.value("shot").toString()));
            const QString which = a.value("which").toString("start");
            QString prompt = s->prompt;
            if (!a.value("prompt").toString().isEmpty())
                prompt += QStringLiteral(". ") + a.value("prompt").toString();
            prompt += which == QLatin1String("end")
                          ? QStringLiteral(". The last frame of the shot.")
                          : QStringLiteral(". The first frame of the shot.");
            const QJsonObject request{{"kind", "image"},
                                      {"prompt", prompt.left(4000)},
                                      {"client", QJsonObject{{"surface", "agent"}}}};
            QString why;
            if (!SpendGate::instance().approve(actor(),
                                               tr("Keyframe · %1 %2").arg(s->id, s->title),
                                               QJsonArray{request},
                                               &why))
                return err(why);
            const QString id = s->id;
            emit busyChanged(id, QStringLiteral("keyframe"));
            const QString key = OneshotApi::instance().submitGeneration(request, generatedDir());
            whenGenerated(key,
                          QStringLiteral("generate_keyframe"),
                          [this, id, which](const QString &path) {
                              if (Shot *shot = find(id)) {
                                  (which == QLatin1String("end") ? shot->keyframeEnd
                                                                 : shot->keyframeStart)
                                      = path;
                                  save();
                                  if (which != QLatin1String("end"))
                                      layout(tr("keyframe %1").arg(id));
                              }
                              emit busyChanged(id, QString());
                          });
            return QJsonObject{{"ok", true},
                               {"status", "queued"},
                               {"job", key},
                               {"note", "The keyframe appears on the Storyboard track when ready."}};
        });

    add("set_reference",
        "Attach a baseline video to a shot (a Blender render, phone clip or earlier cut). Its "
        "motion and layout guide the generated video. Optional.",
        QJsonObject{{"shot", shotArg},
                    {"path",
                     QJsonObject{{"type", "string"},
                                 {"description",
                                  "Absolute path of an .mp4 file; empty to remove."}}}},
        {"shot", "path"},
        [this](const QJsonObject &a) -> QJsonObject {
            Shot *s = find(a.value("shot").toString());
            if (!s)
                return err(QStringLiteral("No shot %1.").arg(a.value("shot").toString()));
            const QString path = a.value("path").toString();
            if (!path.isEmpty() && !QFileInfo::exists(path))
                return err(QStringLiteral("File not found: %1").arg(path));
            if (!path.isEmpty() && QFileInfo(path).suffix().toLower() != QLatin1String("mp4"))
                return err(QStringLiteral("References must be .mp4 for now."));
            s->reference = path;
            save();
            return QJsonObject{{"ok", true}};
        });

    add("generate_shot",
        "Generate the shot's video from its keyframes (first frame, and last frame if any) and "
        "reference video if any. Use quality `draft` (about a quarter of the cost) until the user "
        "likes it, then `final` only for the take they keep. Each run adds a take.",
        QJsonObject{{"shot", shotArg},
                    {"quality",
                     QJsonObject{{"type", "string"}, {"enum", QJsonArray{"draft", "final"}}}}},
        {"shot"},
        [this](const QJsonObject &a) -> QJsonObject {
            Shot *s = find(a.value("shot").toString());
            if (!s)
                return err(QStringLiteral("No shot %1.").arg(a.value("shot").toString()));
            const QString quality = a.value("quality").toString("draft");
            // Reference roles are known before uploading, so the quote can check the model takes them.
            QList<QPair<QString, QString>> refs; // role, path
            if (!s->keyframeStart.isEmpty())
                refs.append({QStringLiteral("first_frame"), s->keyframeStart});
            if (!s->keyframeEnd.isEmpty())
                refs.append({QStringLiteral("last_frame"), s->keyframeEnd});
            if (!s->reference.isEmpty())
                refs.append({QStringLiteral("motion_reference"), s->reference});
            QJsonObject request{{"kind", "video"},
                                {"quality", quality},
                                {"prompt", s->prompt.left(4000)},
                                {"params", QJsonObject{{"durationSec", qMin(15.0, s->duration)}}},
                                {"client", QJsonObject{{"surface", "agent"}}}};
            QJsonArray pending;
            for (const auto &r : refs)
                pending.append(QJsonObject{{"uploadId", "pending"}, {"role", r.first}});
            if (!pending.isEmpty())
                request["references"] = pending;
            QString why;
            if (!SpendGate::instance().approve(actor(),
                                               tr("%1 · %2 %3")
                                                   .arg(quality == QLatin1String("final")
                                                            ? tr("Final")
                                                            : tr("Draft"),
                                                        s->id,
                                                        s->title),
                                               QJsonArray{request},
                                               &why))
                return err(why);
            // Approved: now upload (nothing is uploaded for a declined spend).
            const QString id = s->id;
            emit busyChanged(id, quality);
            QJsonArray uploaded;
            for (const auto &r : refs) {
                QString problem;
                const QString uploadId = uploadAndWait(r.second, &problem);
                if (uploadId.isEmpty()) {
                    emit busyChanged(id, QString());
                    return err(
                        tr("Couldn't upload %1: %2").arg(QFileInfo(r.second).fileName(), problem));
                }
                uploaded.append(QJsonObject{{"uploadId", uploadId}, {"role", r.first}});
            }
            if (!uploaded.isEmpty())
                request["references"] = uploaded;
            const QString key = OneshotApi::instance().submitGeneration(request, generatedDir());
            whenGenerated(
                key, QStringLiteral("generate_shot"), [this, id, quality](const QString &path) {
                    if (Shot *shot = find(id)) {
                        shot->takes.append(QJsonObject{{"path", path}, {"quality", quality}});
                        // The newest take shows, unless a final was already chosen.
                        const bool keepFinal = shot->status() == QLatin1String("final")
                                               && quality != QLatin1String("final");
                        if (!keepFinal)
                            shot->chosenTake = int(shot->takes.size()) - 1;
                        save();
                        layout(tr("take for %1").arg(id));
                    }
                    emit busyChanged(id, QString());
                });
            return QJsonObject{{"ok", true},
                               {"status", "queued"},
                               {"job", key},
                               {"note", "The take appears on the Storyboard track when ready."}};
        });

    add("choose_take",
        "Show a different take for a shot (index into its takes, 0 = first).",
        QJsonObject{{"shot", shotArg}, {"take", QJsonObject{{"type", "integer"}}}},
        {"shot", "take"},
        [this](const QJsonObject &a) -> QJsonObject {
            Shot *s = find(a.value("shot").toString());
            if (!s)
                return err(QStringLiteral("No shot %1.").arg(a.value("shot").toString()));
            const int take = a.value("take").toInt();
            if (take < 0 || take >= s->takes.size())
                return err(
                    QStringLiteral("Shot %1 has %2 take(s).").arg(s->id).arg(s->takes.size()));
            s->chosenTake = take;
            save();
            layout(tr("choose take %1 for %2").arg(take).arg(s->id));
            return QJsonObject{{"ok", true}};
        });
}

} // namespace Oneshot
