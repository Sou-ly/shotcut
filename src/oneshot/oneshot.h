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

class QDockWidget;
class QMainWindow;

namespace Shotcut {
namespace Mcp {
class McpServer;
}
} // namespace Shotcut

namespace Oneshot {

// The one hook from Shotcut into Oneshot (called from MainWindow's constructor).
// Registers the gateway tools, exposes them to MCP clients through the gateway, and
// creates the agent panel. Keeping it to one call keeps the fork easy to rebase on
// upstream Shotcut. Returns the agent dock so MainWindow can place it.
QDockWidget *install(QMainWindow *window, Shotcut::Mcp::McpServer *mcp);

} // namespace Oneshot

#endif // ONESHOT_ONESHOT_H
