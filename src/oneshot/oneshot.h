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

#ifndef ONESHOT_ONESHOT_H
#define ONESHOT_ONESHOT_H

#include <QString>

class QDockWidget;
class QMainWindow;

namespace Shotcut {
namespace Mcp {
class McpServer;
}
} // namespace Shotcut

namespace Oneshot {

// Starts the MCP server on a fixed port (setting oneshot/mcpPort, default 47680; any free
// port if taken) with a bearer token (oneshot/mcpToken, made once), so external agents
// such as Claude Code can be configured once and keep working. Called by MainWindow.
bool startMcp(Shotcut::Mcp::McpServer *mcp);
QString mcpEndpoint();
QString mcpToken();

// The one hook from Shotcut into Oneshot (called from MainWindow's constructor).
// Registers the gateway tools, exposes them to MCP clients through the gateway, and
// creates the agent panel. Keeping it to one call keeps the fork easy to rebase on
// upstream Shotcut. Returns the agent dock so MainWindow can place it.
QDockWidget *install(QMainWindow *window, Shotcut::Mcp::McpServer *mcp);

// Packaged apps (oneshot/package-macos.sh, package-windows.sh) carry MLT, its data and frei0r
// next to the executable; point MLT there before it starts. `argv0` is argv[0]. No-op in a
// build tree or when the variables are already set.
void useBundledMlt(const char *argv0);

} // namespace Oneshot

#endif // ONESHOT_ONESHOT_H
