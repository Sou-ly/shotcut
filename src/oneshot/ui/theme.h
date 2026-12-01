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

#ifndef ONESHOT_THEME_H
#define ONESHOT_THEME_H

#include <QColor>
#include <QString>

namespace Oneshot {

// Design tokens from docs/design/mockups/main.html (oneshot-cloud). One place, so the
// widgets, the QML panel and the palette agree.
namespace Theme {
inline const QColor bg{"#0d0f13"};        // window background
inline const QColor panel{"#12151b"};     // side panels, top bar
inline const QColor raised{"#1c212b"};    // user bubble, selected tab
inline const QColor selection{"#2a3a55"}; // ordinary selection (not the agent)
inline const QColor line{"#232833"};      // separators
inline const QColor line2{"#2a303c"};     // control borders
inline const QColor text{"#e7e9ee"};
inline const QColor muted{"#8a93a3"};
inline const QColor faint{"#6f7889"};
inline const QColor accent{"#f5a524"}; // the agent's colour: mode, working, live
inline const QColor accentText{"#f5b041"};
inline const QColor accentInk{"#1a1206"}; // text on accent
inline const QColor link{"#7aa7ff"};      // @mentions, usage meter
inline const QColor chipBg{"#1c2740"};
inline const QColor chipText{"#9fbcff"};
inline const QColor good{"#7fd1a8"};
inline const QColor bad{"#f08a82"};
inline const QColor timeline{"#101318"};
inline const QColor lane{"#151920"};
inline const QColor player{"#0a0c0f"};
} // namespace Theme

// Applies the Oneshot palette and window chrome to the whole app (Shotcut's own timeline
// and player QML follow the application palette, so they pick it up too).
void applyTheme();

// The font families to use: Inter / JetBrains Mono when installed, else system fonts.
QString uiFontFamily();
QString monoFontFamily();

} // namespace Oneshot

#endif // ONESHOT_THEME_H
