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

#ifndef ONESHOT_WORKSPACE_H
#define ONESHOT_WORKSPACE_H

class QDockWidget;
class QMainWindow;

namespace Oneshot {

// The Oneshot window layout from the mockup:
//   top bar · media (MediaDock) left · player centre · agent right · timeline bottom,
//   full width. Every other Shotcut panel and the classic toolbar are hidden; they are still
//   in the View menu. View → Oneshot Layout re-applies it after switching Shotcut layouts.
void applyWorkspace(QMainWindow *window, QDockWidget *agentDock);

} // namespace Oneshot

#endif // ONESHOT_WORKSPACE_H
