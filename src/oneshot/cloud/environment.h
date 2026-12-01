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

#ifndef ONESHOT_ENVIRONMENT_H
#define ONESHOT_ENVIRONMENT_H

#include <QString>

// What this build is, fixed at build time by oneshot/oneshot.cmake (ONESHOT_ENV, presets).
namespace Oneshot::Environment {

// "local", "staging" or "prod".
QString name();
bool isProd();
// Developer tools: the Claude Code agent, ONESHOT_* test hooks, ONESHOT_TOKEN, a custom server
// URL. Built into local and staging builds only.
bool devTools();
// The server this build talks to: ONESHOT_API_URL (dev tools only), else the build's default.
QString apiUrl();
// e.g. "0.3.0" (prod) or "0.3.0-staging+1a2b3c4d5e".
QString version();
// "Oneshot/0.3.0 (macOS 15.5; staging)": sent with every request.
QByteArray userAgent();

} // namespace Oneshot::Environment

#endif // ONESHOT_ENVIRONMENT_H
