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

#include "thumbnails.h"

#include "mltcontroller.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>

namespace Oneshot {

QString mediaKind(const QString &path)
{
    const QString s = QFileInfo(path).suffix().toLower();
    if (QStringList{"wav", "mp3", "aac", "m4a", "flac", "ogg", "opus"}.contains(s))
        return QStringLiteral("audio");
    if (QStringList{"png", "jpg", "jpeg", "webp", "gif", "tif", "tiff", "bmp"}.contains(s))
        return QStringLiteral("image");
    return QStringLiteral("video");
}

QString thumbnailUrl(const QString &path)
{
    const QString kind = mediaKind(path);
    if (kind == QLatin1String("audio"))
        return QString();
    const QFileInfo fi(path);
    const QByteArray key
        = QCryptographicHash::hash((path + fi.lastModified().toString(Qt::ISODate)).toUtf8(),
                                   QCryptographicHash::Sha1)
              .toHex();
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                        + "/oneshot-thumbs";
    const QString out = dir + "/" + QString::fromLatin1(key) + ".png";
    if (!QFileInfo::exists(out)) {
        QDir().mkpath(dir);
        QImage image;
        if (kind == QLatin1String("image")) {
            image = QImage(path).scaled(160,
                                        90,
                                        Qt::KeepAspectRatioByExpanding,
                                        Qt::SmoothTransformation);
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

} // namespace Oneshot
