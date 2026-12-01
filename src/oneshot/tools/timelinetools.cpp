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

#include "timelinetools.h"

#include "Logger.h"

#include "commands/timelinecommands.h"
#include "docks/timelinedock.h"
#include "mainwindow.h"
#include "mltcontroller.h"
#include "models/markersmodel.h"
#include "models/multitrackmodel.h"
#include "oneshot/gateway/toolgateway.h"
#include "player.h"
#include "settings.h"

#include <QFileInfo>
#include <QFont>
#include <QJsonArray>
#include <QUndoStack>

#include <cmath>

namespace Oneshot {

namespace {

using Shotcut::Mcp::ToolDefinition;

double fps()
{
    const double f = MLT.profile().fps();
    return f > 0 ? f : 25.0;
}
int toFrames(double seconds)
{
    return int(std::lround(seconds * fps()));
}
double toSeconds(int frames)
{
    return std::round(frames / fps() * 1000.0) / 1000.0;
}
TimelineDock *timeline()
{
    return MAIN.timelineDock();
}
MultitrackModel *model()
{
    return timeline()->model();
}
QJsonObject err(const QString &message)
{
    return QJsonObject{{"error", message}};
}
QJsonObject clipTarget(int track, int clip)
{
    return QJsonObject{{"kind", "clip"}, {"track", track}, {"clip", clip}};
}

// Schema helpers -------------------------------------------------------------------
QJsonObject num(const QString &description)
{
    return QJsonObject{{"type", "number"}, {"description", description}};
}
QJsonObject integer(const QString &description)
{
    return QJsonObject{{"type", "integer"}, {"description", description}};
}
QJsonObject str(const QString &description)
{
    return QJsonObject{{"type", "string"}, {"description", description}};
}
QJsonObject boolean(const QString &description)
{
    return QJsonObject{{"type", "boolean"}, {"description", description}};
}
QJsonObject schema(const QJsonObject &properties, const QStringList &required)
{
    return QJsonObject{{"type", "object"},
                       {"properties", properties},
                       {"required", QJsonArray::fromStringList(required)}};
}

// Model access ---------------------------------------------------------------------
int trackCount()
{
    return model()->trackList().size();
}

std::unique_ptr<Mlt::Playlist> playlist(int track)
{
    if (!model()->tractor() || track < 0 || track >= trackCount())
        return nullptr;
    std::unique_ptr<Mlt::Producer> p(
        model()->tractor()->track(model()->trackList().at(track).mlt_index));
    if (!p || !p->is_valid())
        return nullptr;
    return std::unique_ptr<Mlt::Playlist>(new Mlt::Playlist(*p));
}

// Validates (track, clip) and returns an error message, or empty if fine.
QString checkClip(int track, int clip, bool allowBlank = false)
{
    if (track < 0 || track >= trackCount())
        return QStringLiteral("No track %1. Call project_map for valid tracks.").arg(track);
    if (timeline()->isTrackLocked(track))
        return QStringLiteral("Track %1 is locked.").arg(track);
    auto pl = playlist(track);
    if (!pl || clip < 0 || clip >= pl->count())
        return QStringLiteral("No clip %1 on track %2. Call project_map for valid clips.")
            .arg(clip)
            .arg(track);
    if (!allowBlank && pl->is_blank(clip))
        return QStringLiteral("Clip %1 on track %2 is a blank gap.").arg(clip).arg(track);
    if (model()->isTransition(*pl, clip))
        return QStringLiteral("Clip %1 on track %2 is a transition.").arg(clip).arg(track);
    return QString();
}

int clipIndexAt(int track, int frame)
{
    auto pl = playlist(track);
    return pl ? pl->get_clip_index_at(frame) : -1;
}

QString clipName(Mlt::ClipInfo &info)
{
    if (info.cut && info.cut->get("shotcut:caption"))
        return QString::fromUtf8(info.cut->get("shotcut:caption"));
    if (info.producer && info.producer->get("shotcut:caption"))
        return QString::fromUtf8(info.producer->get("shotcut:caption"));
    return QFileInfo(QString::fromUtf8(info.resource ? info.resource : "")).fileName();
}

// Ensures a timeline with at least one track of the right kind; returns the track index.
int ensureTrack(int requested, bool audio)
{
    model()->createIfNeeded();
    if (requested >= 0 && requested < trackCount())
        return requested;
    for (int i = 0; i < trackCount(); ++i) {
        const bool isAudio = model()->trackList().at(i).type == AudioTrackType;
        if (isAudio == audio)
            return i;
    }
    MAIN.undoStack()->push(new Timeline::AddTrackCommand(*model(), !audio));
    for (int i = 0; i < trackCount(); ++i) {
        if ((model()->trackList().at(i).type == AudioTrackType) == audio)
            return i;
    }
    return 0;
}

// After an agent edit the player should show the timeline (Shotcut only does this in its own
// UI paths). With nothing open, load the multitrack the way MainWindow::seekTimeline does.
void showTimelineInPlayerImpl()
{
    auto *multitrack = MAIN.multitrack();
    if (!multitrack || !multitrack->is_valid())
        return;
    if (!MLT.producer() || !MLT.producer()->is_valid()) {
        MLT.setProducer(new Mlt::Producer(*multitrack));
        MAIN.player()->onProducerOpened(false);
        MAIN.player()->switchToTab(Player::ProjectTabIndex);
    } else if ((void *) MLT.producer()->get_producer() != (void *) multitrack->get_producer()) {
        MAIN.seekTimeline(qMax(0, timeline()->position()), false);
    }
}

} // namespace

QString mediaClipXml(const QString &path,
                     double seconds,
                     const QPair<QString, QString> &tag,
                     QString *error,
                     bool *audioOnly,
                     double *length)
{
    auto fail = [error](const QString &m) {
        if (error)
            *error = m;
        return QString();
    };
    if (!QFileInfo::exists(path))
        return fail(QStringLiteral("File not found: %1").arg(path));
    Mlt::Producer producer(MLT.profile(), path.toUtf8().constData());
    if (!producer.is_valid())
        return fail(QStringLiteral("Shotcut can't open %1.").arg(path));
    // Stills are endless in MLT; give them Shotcut's default duration (as its own open path
    // does), or the one asked for. Detect them by length too: depending on the MLT build an
    // image may open through avformat, which setImageDurationFromDefault doesn't recognise.
    MLT.setImageDurationFromDefault(&producer);
    if (producer.get_length() >= INT_MAX / 2) {
        producer.set("length", qRound(fps() * Mlt::kMaxImageDurationSecs));
        producer.set_in_and_out(0, qRound(fps() * Settings.imageDuration()) - 1);
    }
    if (seconds > 0) {
        const int frames = qMax(1, toFrames(seconds));
        if (frames > producer.get_length())
            return fail(QStringLiteral("That file is only %1 s long.")
                            .arg(toSeconds(producer.get_length())));
        producer.set_in_and_out(0, frames - 1);
    }
    if (!tag.first.isEmpty())
        producer.set(tag.first.toUtf8().constData(), tag.second.toUtf8().constData());
    // Same test Shotcut uses: avformat sets video_index to -1 for audio-only files.
    if (audioOnly)
        *audioOnly = producer.get("video_index") && producer.get_int("video_index") == -1;
    if (length)
        *length = toSeconds(producer.get_playtime());
    return MLT.XML(&producer);
}

QString textCardXml(const QString &text,
                    double seconds,
                    const QString &position,
                    const QString &background,
                    const QPair<QString, QString> &tag)
{
    Mlt::Filter filter(MLT.profile(), "dynamictext");
    if (!filter.is_valid())
        return QString();
    const int frames = qMax(1, toFrames(seconds));
    Mlt::Producer p(MLT.profile(), "color:");
    p.set("resource", background.toUtf8().constData());
    p.set("mlt_image_format", "rgba");
    p.set("length", frames);
    p.set_in_and_out(0, frames - 1);
    p.set("shotcut:caption", text.left(40).toUtf8().constData());
    if (!tag.first.isEmpty())
        p.set(tag.first.toUtf8().constData(), tag.second.toUtf8().constData());
    // Same look as Shotcut's Text producer: bold white with a dark outline.
    const int w = MLT.profile().width(), h = MLT.profile().height();
    filter.set("shotcut:filter", "dynamicText");
    filter.set("argument", text.toUtf8().constData());
    filter.set("family", "Helvetica");
    filter.set("weight", int(QFont::Bold));
    filter.set("outline", 3);
    filter.set("fgcolour", "#ffffffff");
    filter.set("bgcolour", "#00000000");
    filter.set("olcolour", "#aa000000");
    filter.set("style", "normal");
    filter.set("size", qMax(12, h / 14));
    filter.set("halign", "center");
    filter.set("valign", position == QLatin1String("middle") ? "middle" : "top");
    const QString geometry
        = position == QLatin1String("top")
              ? QStringLiteral("0 %1 %2 %3 1").arg(h / 20).arg(w).arg(h / 4)
          : position == QLatin1String("middle")
              ? QStringLiteral("0 0 %1 %2 1").arg(w).arg(h)
              : QStringLiteral("0 %1 %2 %3 1").arg(qRound(0.75 * h)).arg(w).arg(h / 4);
    filter.set("geometry", geometry.toUtf8().constData());
    p.attach(filter);
    return MLT.XML(&p);
}

int namedVideoTrack(const QString &name)
{
    model()->createIfNeeded();
    for (int i = 0; i < trackCount(); ++i) {
        if (model()->getTrackName(i) == name && model()->trackList().at(i).type == VideoTrackType)
            return i;
    }
    MAIN.undoStack()->push(new Timeline::AddTrackCommand(*model(), true));
    // The new video track has the highest number.
    int best = -1;
    for (int i = 0; i < trackCount(); ++i) {
        const auto &t = model()->trackList().at(i);
        if (t.type == VideoTrackType
            && (best < 0 || t.number > model()->trackList().at(best).number))
            best = i;
    }
    if (best >= 0)
        MAIN.undoStack()->push(new Timeline::NameTrackCommand(*model(), best, name));
    return best;
}

namespace {
QString clockOf(double seconds)
{
    const int s = int(seconds + 0.5);
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
}
} // namespace

Scope selectionScope()
{
    Scope scope;
    if (!model()->tractor() || !trackCount()) {
        scope.label = QObject::tr("Project");
        return scope;
    }
    const auto selection = timeline()->selection();
    if (selection.isEmpty()) {
        const int t = qBound(0, timeline()->currentTrack(), trackCount() - 1);
        scope.tracks = {t};
        scope.label = QObject::tr("%1 · whole track").arg(model()->getTrackName(t));
        return scope;
    }
    double start = 1e18, end = -1;
    QStringList names;
    for (const QPoint &p : selection) {
        auto info = model()->getClipInfo(p.y(), p.x());
        if (!info)
            continue;
        start = qMin(start, toSeconds(info->start));
        end = qMax(end, toSeconds(info->start + info->frame_count));
        if (!scope.tracks.contains(p.y()))
            scope.tracks << p.y();
        names << clipName(*info);
    }
    std::sort(scope.tracks.begin(), scope.tracks.end());
    scope.start = start;
    scope.end = end;
    QStringList trackNames;
    for (int t : scope.tracks)
        trackNames << model()->getTrackName(t);
    const QString range = QStringLiteral("%1–%2").arg(clockOf(start), clockOf(end));
    scope.label = selection.size() == 1
                      ? QStringLiteral("%1 · %2 · %3").arg(trackNames.first(), names.value(0), range)
                      : QObject::tr("%1 clips on %2 · %3")
                            .arg(selection.size())
                            .arg(trackNames.join(", "), range);
    return scope;
}

void refreshTimelineView()
{
    showTimelineInPlayerImpl();
    QMetaObject::invokeMethod(timeline(), "zoomToFit");
}

void selectClip(int track, int clip)
{
    timeline()->setSelection(QList<QPoint>{QPoint(clip, track)});
}

QJsonObject projectMap()
{
    QJsonObject map;
    map["fps"] = fps();
    map["playhead_seconds"] = toSeconds(qMax(0, timeline()->position()));
    QJsonArray selection;
    for (const QPoint &p : timeline()->selection())
        selection.append(QJsonObject{{"track", p.y()}, {"clip", p.x()}});
    map["selection"] = selection;

    QJsonArray tracks;
    int durationFrames = 0;
    for (int t = 0; t < trackCount(); ++t) {
        auto pl = playlist(t);
        if (!pl)
            continue;
        QJsonArray clips;
        for (int c = 0; c < pl->count(); ++c) {
            std::unique_ptr<Mlt::ClipInfo> info(pl->clip_info(c));
            if (!info)
                continue;
            QJsonObject clip{{"clip", c},
                             {"start", toSeconds(info->start)},
                             {"duration", toSeconds(info->frame_count)}};
            if (pl->is_blank(c)) {
                clip["blank"] = true;
            } else {
                clip["name"] = clipName(*info);
                clip["source_in"] = toSeconds(info->frame_in);
                if (model()->isTransition(*pl, c))
                    clip["transition"] = true;
            }
            clips.append(clip);
            durationFrames = qMax(durationFrames, info->start + info->frame_count);
        }
        const auto &tr = model()->trackList().at(t);
        tracks.append(QJsonObject{{"track", t},
                                  {"name", model()->getTrackName(t)},
                                  {"type", tr.type == AudioTrackType ? "audio" : "video"},
                                  {"locked", timeline()->isTrackLocked(t)},
                                  {"clips", clips}});
    }
    map["tracks"] = tracks;
    map["duration_seconds"] = toSeconds(durationFrames);

    QJsonArray markers;
    const auto list = timeline()->markersModel()->getMarkers();
    for (int i = 0; i < list.size(); ++i) {
        markers.append(QJsonObject{{"marker", i},
                                   {"text", list[i].text},
                                   {"start", toSeconds(list[i].start)},
                                   {"end", toSeconds(list[i].end)}});
    }
    map["markers"] = markers;
    return map;
}

// ⌘K: does a call stay inside the selected tracks and range? Clip positions are read live,
// so splits and trims inside the selection keep working.
bool withinScope(const QString &tool, const QJsonObject &a, const Scope &s, QString *why)
{
    auto fail = [why](const QString &m) {
        if (why)
            *why = m;
        return false;
    };
    if (!s.shot.isEmpty()) {
        if (a.value("shot").toString() == s.shot)
            return true;
        return fail(QStringLiteral("only shot %1 is selected.").arg(s.shot));
    }
    if (tool.endsWith(QLatin1String("_shot")) || tool == QLatin1String("generate_keyframe")
        || tool == QLatin1String("create_storyboard") || tool == QLatin1String("set_reference")
        || tool == QLatin1String("choose_take"))
        return fail(QStringLiteral("storyboard changes need a shot selected, not timeline clips."));
    constexpr double eps = 0.02;
    const bool ranged = s.start >= 0;
    auto timeOk = [&](double t) { return !ranged || (t >= s.start - eps && t <= s.end + eps); };
    auto trackOk = [&](int t) { return s.tracks.isEmpty() || s.tracks.contains(t); };
    auto trackName = [](int t) {
        return t >= 0 && t < trackCount() ? model()->getTrackName(t) : QString::number(t);
    };

    if (a.contains("track")) {
        const int t = a.value("track").toInt();
        if (!trackOk(t))
            return fail(QStringLiteral("track %1 isn't selected.").arg(trackName(t)));
        if (a.contains("clip")) {
            auto pl = playlist(t);
            const int c = a.value("clip").toInt();
            if (pl && c >= 0 && c < pl->count()) {
                std::unique_ptr<Mlt::ClipInfo> info(pl->clip_info(c));
                const double start = toSeconds(info->start),
                             end = toSeconds(info->start + info->frame_count);
                if (ranged && (start < s.start - eps || end > s.end + eps))
                    return fail(
                        QStringLiteral("clip %1 on %2 (%3–%4 s) isn't in the selected range.")
                            .arg(c)
                            .arg(trackName(t))
                            .arg(start)
                            .arg(end));
            }
            // A ripple would move clips after the selection.
            const bool ripple = a.value("ripple").toBool(tool == QLatin1String("remove_clip"));
            if (ripple && ranged && pl && toSeconds(pl->get_playtime()) > s.end + eps)
                return fail(QStringLiteral("a ripple edit would move the clips after the "
                                           "selection. Ask whether to ripple or leave a gap."));
        }
    } else if (tool == QLatin1String("add_clip") || tool == QLatin1String("add_title")
               || tool == QLatin1String("generate_media")) {
        if (!s.tracks.isEmpty())
            return fail(QStringLiteral("give a 'track' that is selected (%1).")
                            .arg(trackName(s.tracks.first())));
    }
    if (a.contains("to_track") && !trackOk(a.value("to_track").toInt()))
        return fail(
            QStringLiteral("track %1 isn't selected.").arg(trackName(a.value("to_track").toInt())));
    for (const char *key : {"at_seconds", "to_seconds", "end_seconds"}) {
        if (a.contains(key) && !timeOk(a.value(key).toDouble()))
            return fail(QStringLiteral("%1 s is outside the selected range (%2–%3 s).")
                            .arg(a.value(key).toDouble())
                            .arg(s.start)
                            .arg(s.end));
    }
    return true;
}

void registerTimelineTools(ToolGateway &gateway)
{
    gateway.setScopeChecker(withinScope);

    auto add = [&gateway](const QString &name,
                          const QString &description,
                          const QJsonObject &parameters,
                          bool writes,
                          ToolDefinition::Handler handler) {
        GatewayTool t;
        t.definition.name = name;
        t.definition.description = description;
        t.definition.parameters = parameters;
        t.definition.handler = std::move(handler);
        t.writes = writes;
        gateway.registerTool(t);
    };

    // ---------------------------------------------------------------- read
    add("project_map",
        "The whole timeline: tracks (index, name, video/audio, locked) and their clips (index, "
        "name, start, duration in seconds; blank gaps are listed and count as clips), markers, "
        "playhead and selection. Call it again after edits, because clip indexes shift.",
        schema({}, {}),
        false,
        [](const QJsonObject &) { return projectMap(); });

    add("get_focus",
        "What the user is looking at: playhead time, selected clips and the current track.",
        schema({}, {}),
        false,
        [](const QJsonObject &) {
            QJsonArray selection;
            for (const QPoint &p : timeline()->selection())
                selection.append(QJsonObject{{"track", p.y()}, {"clip", p.x()}});
            return QJsonObject{{"playhead_seconds", toSeconds(qMax(0, timeline()->position()))},
                               {"current_track", timeline()->currentTrack()},
                               {"selection", selection}};
        });

    // ---------------------------------------------------------------- edit
    add("add_clip",
        "Put a media file (video, audio or image) on the timeline. Without at_seconds it is "
        "appended to the end of the track. mode 'overwrite' (default) places it without moving "
        "other clips; 'insert' pushes later clips right.",
        schema({{"path", str("Absolute path of the media file.")},
                {"track", integer("Track index. Omit to use the first track of the right kind.")},
                {"at_seconds", num("Timeline position. Omit to append.")},
                {"duration_seconds",
                 num("How long it stays on the timeline (stills: any length; video: up to its "
                     "length). Optional.")},
                {"mode",
                 QJsonObject{{"type", "string"}, {"enum", QJsonArray{"overwrite", "insert"}}}}},
               {"path"}),
        true,
        [](const QJsonObject &a) {
            const QString path = a.value("path").toString();
            if (!QFileInfo::exists(path))
                return err(QStringLiteral("File not found: %1").arg(path));
            QString problem;
            bool audioOnly = false;
            double seconds = 0;
            const QString xml = mediaClipXml(path,
                                             a.value("duration_seconds").toDouble(0),
                                             {},
                                             &problem,
                                             &audioOnly,
                                             &seconds);
            if (xml.isEmpty())
                return err(problem);
            const int track = ensureTrack(a.contains("track") ? a.value("track").toInt() : -1,
                                          audioOnly);
            if (timeline()->isTrackLocked(track))
                return err(QStringLiteral("Track %1 is locked.").arg(track));
            int clip = -1;
            if (a.contains("at_seconds")) {
                const int frame = qMax(0, toFrames(a.value("at_seconds").toDouble()));
                if (a.value("mode").toString() == QLatin1String("insert"))
                    MAIN.undoStack()->push(new Timeline::InsertCommand(*model(),
                                                                       *timeline()->markersModel(),
                                                                       track,
                                                                       frame,
                                                                       xml,
                                                                       false));
                else
                    MAIN.undoStack()->push(
                        new Timeline::OverwriteCommand(*model(), track, frame, xml, false));
                clip = clipIndexAt(track, frame);
            } else {
                MAIN.undoStack()->push(
                    new Timeline::AppendCommand(*model(), track, xml, false, false));
                auto pl = playlist(track);
                clip = pl ? pl->count() - 1 : -1;
            }
            showTimelineInPlayerImpl();
            // Read the real position back; a new timeline's placeholder blank can shift it.
            auto pl = playlist(track);
            const int start = (pl && clip >= 0) ? pl->clip_start(clip) : 0;
            return QJsonObject{{"ok", true},
                               {"track", track},
                               {"clip", clip},
                               {"start", toSeconds(start)},
                               {"duration", seconds},
                               {"targets", QJsonArray{clipTarget(track, clip)}}};
        });

    add("split_clip",
        "Cut a clip in two at a timeline time.",
        schema({{"track", integer("Track index.")},
                {"clip", integer("Clip index on that track.")},
                {"at_seconds", num("Timeline time of the cut; must be inside the clip.")}},
               {"track", "clip", "at_seconds"}),
        true,
        [](const QJsonObject &a) {
            const int track = a.value("track").toInt(), clip = a.value("clip").toInt();
            const QString problem = checkClip(track, clip);
            if (!problem.isEmpty())
                return err(problem);
            if (!timeline()->split(track, clip, toFrames(a.value("at_seconds").toDouble())))
                return err(
                    QStringLiteral("at_seconds must be inside the clip (not on its edges)."));
            return QJsonObject{{"ok", true},
                               {"targets",
                                QJsonArray{clipTarget(track, clip), clipTarget(track, clip + 1)}}};
        });

    add("trim_clip",
        "Shorten a clip from its start and/or end. Positive seconds remove material; negative "
        "seconds extend it back if the source allows. ripple=true closes the gap.",
        schema({{"track", integer("Track index.")},
                {"clip", integer("Clip index.")},
                {"trim_start_seconds", num("Seconds to remove from the clip's start.")},
                {"trim_end_seconds", num("Seconds to remove from the clip's end.")},
                {"ripple", boolean("Shift later clips to close the gap. Default false.")}},
               {"track", "clip"}),
        true,
        [](const QJsonObject &a) {
            const int track = a.value("track").toInt(), clip = a.value("clip").toInt();
            const bool ripple = a.value("ripple").toBool(false);
            const QString problem = checkClip(track, clip);
            if (!problem.isEmpty())
                return err(problem);
            const int inDelta = toFrames(a.value("trim_start_seconds").toDouble());
            const int outDelta = toFrames(a.value("trim_end_seconds").toDouble());
            if (!inDelta && !outDelta)
                return err(QStringLiteral("Give trim_start_seconds and/or trim_end_seconds."));
            auto *markers = timeline()->markersModel();
            int target = clip;
            if (outDelta) {
                if (!model()->trimClipOutValid(track, clip, outDelta, ripple))
                    return err(QStringLiteral("That end trim is not possible for this clip."));
                MAIN.undoStack()->push(new Timeline::TrimClipOutCommand(*model(),
                                                                        *markers,
                                                                        track,
                                                                        clip,
                                                                        outDelta,
                                                                        ripple));
            }
            if (inDelta) {
                if (!model()->trimClipInValid(track, clip, inDelta, ripple))
                    return err(QStringLiteral("That start trim is not possible for this clip."));
                MAIN.undoStack()->push(new Timeline::TrimClipInCommand(*model(),
                                                                       *markers,
                                                                       track,
                                                                       clip,
                                                                       inDelta,
                                                                       ripple));
                // Without ripple a blank appears before the clip, so it moves one index right.
                if (!ripple && clip > 0) {
                    auto pl = playlist(track);
                    if (pl && clip + 1 < pl->count() && pl->is_blank(clip))
                        target = clip + 1;
                } else if (!ripple && clip == 0) {
                    target = 1;
                }
            }
            return QJsonObject{{"ok", true}, {"targets", QJsonArray{clipTarget(track, target)}}};
        });

    add("remove_clip",
        "Delete a clip. ripple=true (default) closes the gap; false leaves a blank.",
        schema({{"track", integer("Track index.")},
                {"clip", integer("Clip index.")},
                {"ripple", boolean("Close the gap. Default true.")}},
               {"track", "clip"}),
        true,
        [](const QJsonObject &a) {
            const int track = a.value("track").toInt(), clip = a.value("clip").toInt();
            const QString problem = checkClip(track, clip);
            if (!problem.isEmpty())
                return err(problem);
            if (a.value("ripple").toBool(true))
                MAIN.undoStack()->push(
                    new Timeline::RemoveCommand(*model(), *timeline()->markersModel(), track, clip));
            else
                MAIN.undoStack()->push(new Timeline::LiftCommand(*model(), track, clip));
            return QJsonObject{{"ok", true}, {"targets", QJsonArray{}}};
        });

    add("move_clip",
        "Move a clip to a new time, optionally on another track of the same kind. It overwrites "
        "whatever is there and leaves a gap where it was.",
        schema({{"track", integer("Track index.")},
                {"clip", integer("Clip index.")},
                {"to_seconds", num("New start time on the timeline.")},
                {"to_track", integer("Destination track. Default: same track.")}},
               {"track", "clip", "to_seconds"}),
        true,
        [](const QJsonObject &a) {
            const int track = a.value("track").toInt(), clip = a.value("clip").toInt();
            const int toTrack = a.contains("to_track") ? a.value("to_track").toInt() : track;
            QString problem = checkClip(track, clip);
            if (problem.isEmpty() && (toTrack < 0 || toTrack >= trackCount()))
                problem = QStringLiteral("No track %1.").arg(toTrack);
            if (problem.isEmpty() && timeline()->isTrackLocked(toTrack))
                problem = QStringLiteral("Track %1 is locked.").arg(toTrack);
            if (problem.isEmpty()
                && model()->trackList().at(track).type != model()->trackList().at(toTrack).type)
                problem = QStringLiteral("A clip can only move between tracks of the same kind.");
            if (!problem.isEmpty())
                return err(problem);
            auto info = model()->getClipInfo(track, clip);
            if (!info || !info->producer)
                return err(QStringLiteral("Can't read that clip."));
            Mlt::Producer p(MLT.profile(),
                            "xml-string",
                            MLT.XML(info->producer).toUtf8().constData());
            p.set_in_and_out(info->frame_in, info->frame_out);
            const QString xml = MLT.XML(&p);
            const int frame = qMax(0, toFrames(a.value("to_seconds").toDouble()));
            MAIN.undoStack()->push(new Timeline::LiftCommand(*model(), track, clip));
            MAIN.undoStack()->push(
                new Timeline::OverwriteCommand(*model(), toTrack, frame, xml, false));
            const int newClip = clipIndexAt(toTrack, frame);
            return QJsonObject{{"ok", true},
                               {"track", toTrack},
                               {"clip", newClip},
                               {"targets", QJsonArray{clipTarget(toTrack, newClip)}}};
        });

    add("fade_in",
        "Fade a clip in from black (video) or silence (audio) over some seconds. 0 removes the "
        "fade.",
        schema({{"track", integer("Track index.")},
                {"clip", integer("Clip index.")},
                {"seconds", num("Fade length.")}},
               {"track", "clip", "seconds"}),
        true,
        [](const QJsonObject &a) {
            const int track = a.value("track").toInt(), clip = a.value("clip").toInt();
            const QString problem = checkClip(track, clip);
            if (!problem.isEmpty())
                return err(problem);
            MAIN.undoStack()->push(
                new Timeline::FadeInCommand(*model(),
                                            track,
                                            clip,
                                            qMax(0, toFrames(a.value("seconds").toDouble()))));
            return QJsonObject{{"ok", true}, {"targets", QJsonArray{clipTarget(track, clip)}}};
        });

    add("fade_out",
        "Fade a clip out to black (video) or silence (audio) over some seconds. 0 removes the "
        "fade.",
        schema({{"track", integer("Track index.")},
                {"clip", integer("Clip index.")},
                {"seconds", num("Fade length.")}},
               {"track", "clip", "seconds"}),
        true,
        [](const QJsonObject &a) {
            const int track = a.value("track").toInt(), clip = a.value("clip").toInt();
            const QString problem = checkClip(track, clip);
            if (!problem.isEmpty())
                return err(problem);
            MAIN.undoStack()->push(
                new Timeline::FadeOutCommand(*model(),
                                             track,
                                             clip,
                                             qMax(0, toFrames(a.value("seconds").toDouble()))));
            return QJsonObject{{"ok", true}, {"targets", QJsonArray{clipTarget(track, clip)}}};
        });

    add("set_volume",
        "Set a clip's audio level in dB (0 = unchanged, -6 = about half as loud, +6 louder).",
        schema({{"track", integer("Track index.")},
                {"clip", integer("Clip index.")},
                {"db", num("Level in dB, -70 to +24.")}},
               {"track", "clip", "db"}),
        true,
        [](const QJsonObject &a) {
            const int track = a.value("track").toInt(), clip = a.value("clip").toInt();
            const QString problem = checkClip(track, clip);
            if (!problem.isEmpty())
                return err(problem);
            if (!timeline()->changeGain(track, clip, qBound(-70.0, a.value("db").toDouble(), 24.0)))
                return err(QStringLiteral(
                    "This clip's volume is keyframed; change it in the Filters panel."));
            return QJsonObject{{"ok", true}, {"targets", QJsonArray{clipTarget(track, clip)}}};
        });

    add("add_title",
        "Put text on screen: a title or caption layer at a time, on the Titles track (made if "
        "missing) or a given video track.",
        schema({{"text", str("The words to show.")},
                {"at_seconds", num("When it appears.")},
                {"duration_seconds", num("How long it stays. Default 3.")},
                {"position",
                 QJsonObject{{"type", "string"}, {"enum", QJsonArray{"top", "middle", "bottom"}}}},
                {"track", integer("Video track index. Optional.")}},
               {"text", "at_seconds"}),
        true,
        [](const QJsonObject &a) {
            const QString text = a.value("text").toString();
            if (text.trimmed().isEmpty())
                return err(QStringLiteral("Give the text to show."));
            const QString xml = textCardXml(text,
                                            a.value("duration_seconds").toDouble(3.0),
                                            a.value("position").toString("bottom"));
            if (xml.isEmpty())
                return err(
                    QStringLiteral("Text isn't available in this build (no dynamictext filter)."));

            const int track = a.contains("track") ? a.value("track").toInt()
                                                  : namedVideoTrack(QStringLiteral("Titles"));
            if (track < 0 || track >= trackCount()
                || model()->trackList().at(track).type != VideoTrackType)
                return err(QStringLiteral("Titles go on a video track."));
            const int frame = qMax(0, toFrames(a.value("at_seconds").toDouble()));
            MAIN.undoStack()->push(
                new Timeline::OverwriteCommand(*model(), track, frame, xml, false));
            const int clip = clipIndexAt(track, frame);
            return QJsonObject{{"ok", true},
                               {"track", track},
                               {"clip", clip},
                               {"targets", QJsonArray{clipTarget(track, clip)}}};
        });

    add("add_marker",
        "Add a marker on the timeline ruler, or a range marker when end_seconds is given.",
        schema({{"at_seconds", num("Marker time.")},
                {"end_seconds", num("End of a range marker. Optional.")},
                {"text", str("Label.")}},
               {"at_seconds", "text"}),
        true,
        [](const QJsonObject &a) {
            if (!model()->tractor())
                return err(QStringLiteral("There is no timeline yet. Add a clip first."));
            Markers::Marker m;
            m.text = a.value("text").toString();
            m.start = qMax(0, toFrames(a.value("at_seconds").toDouble()));
            m.end = a.contains("end_seconds")
                        ? qMax(m.start, toFrames(a.value("end_seconds").toDouble()))
                        : m.start;
            m.color = QColor(QStringLiteral("#0b7a83"));
            timeline()->markersModel()->append(m);
            return QJsonObject{{"ok", true},
                               {"targets",
                                QJsonArray{QJsonObject{{"kind", "time"},
                                                       {"seconds", toSeconds(m.start)}}}}};
        });
}

} // namespace Oneshot
