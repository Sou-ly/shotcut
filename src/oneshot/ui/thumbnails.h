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

#ifndef ONESHOT_THUMBNAILS_H
#define ONESHOT_THUMBNAILS_H

#include <QString>

namespace Oneshot {

// "video", "audio" or "image", from the file name.
QString mediaKind(const QString &path);

// A small frame of a video or image, cached on disk (keyed by path and modification time).
// Returns a file:// URL for QML, or empty for audio and unreadable files.
QString thumbnailUrl(const QString &path);

} // namespace Oneshot

#endif // ONESHOT_THUMBNAILS_H
