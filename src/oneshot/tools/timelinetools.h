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

#ifndef ONESHOT_TIMELINETOOLS_H
#define ONESHOT_TIMELINETOOLS_H

#include <QJsonObject>
#include <QPair>
#include <QString>

namespace Oneshot {

class ToolGateway;
struct Scope;

// Registers the timeline read and edit tools on the gateway:
//   read:  project_map, get_focus
//   edit:  add_clip, split_clip, trim_clip, remove_clip, move_clip, add_marker
// Every edit pushes Shotcut's own QUndoCommands, so undo, autosave and the UI keep working.
// Times are seconds (the model reasons in seconds); tracks and clips are zero-based indexes
// as listed by project_map, where blank gaps count as clips.
void registerTimelineTools(ToolGateway &gateway);

// The compact project map the agent always gets (see the blueprint's Context Engine).
QJsonObject projectMap();

// ⌘K scope from the timeline selection: the selected clips' tracks and time span, or the
// current track when nothing is selected.
Scope selectionScope();

// Clip XML for a media file, `seconds` long (0 = its own length; stills get Shotcut's default),
// optionally tagged with a property (e.g. {"oneshot:shot", id}). Empty on failure (*error).
QString mediaClipXml(const QString &path,
                     double seconds,
                     const QPair<QString, QString> &tag = {},
                     QString *error = nullptr,
                     bool *audioOnly = nullptr,
                     double *length = nullptr);

// Clip XML for on-screen text (Shotcut's Text look) over `background` ("#00000000" = clear).
// Empty when this build has no dynamictext filter.
QString textCardXml(const QString &text,
                    double seconds,
                    const QString &position = QStringLiteral("bottom"),
                    const QString &background = QStringLiteral("#00000000"),
                    const QPair<QString, QString> &tag = {});

// Index of the video track called `name`, created (undoably) when missing.
int namedVideoTrack(const QString &name);

// After edits made outside the tools (e.g. the storyboard): show the timeline in the player and
// zoom it to fit.
void refreshTimelineView();

// Dev/test helper: select clip `clip` on track `track`.
void selectClip(int track, int clip);

} // namespace Oneshot

#endif // ONESHOT_TIMELINETOOLS_H
