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

#include "environment.h"

#include <QSettings>
#include <QSysInfo>

#ifndef ONESHOT_ENV
#define ONESHOT_ENV "local"
#endif
#ifndef ONESHOT_DEFAULT_API_URL
#define ONESHOT_DEFAULT_API_URL "http://localhost:8080/v1"
#endif
#ifndef ONESHOT_VERSION
#define ONESHOT_VERSION "0.0.0-dev"
#endif

namespace Oneshot::Environment {

QString name()
{
    return QStringLiteral(ONESHOT_ENV);
}

bool isProd()
{
    return name() == QLatin1String("prod");
}

bool devTools()
{
#ifdef ONESHOT_DEV_TOOLS
    return true;
#else
    return false;
#endif
}

QString apiUrl()
{
    QString url;
    if (devTools()) {
        url = qEnvironmentVariable("ONESHOT_API_URL");
        if (url.isEmpty()) // set from the agent panel's "Server…" (dev tools only)
            url = QSettings().value(QStringLiteral("oneshot/apiUrl/%1").arg(name())).toString();
    }
    if (url.isEmpty())
        url = QStringLiteral(ONESHOT_DEFAULT_API_URL);
    while (url.endsWith('/'))
        url.chop(1);
    return url;
}

QString version()
{
    return QStringLiteral(ONESHOT_VERSION);
}

QByteArray userAgent()
{
    return QStringLiteral("Oneshot/%1 (%2; %3)")
        .arg(version(), QSysInfo::prettyProductName(), name())
        .toUtf8();
}

} // namespace Oneshot::Environment
