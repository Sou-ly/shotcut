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

#include "theme.h"

#include <QApplication>
#include <QFontDatabase>
#include <QPalette>
#include <QStyleFactory>

namespace Oneshot {

QString uiFontFamily()
{
    static const QString family = QFontDatabase::families().contains("Inter")
                                      ? QStringLiteral("Inter")
                                      : QApplication::font().family();
    return family;
}

QString monoFontFamily()
{
    static const QString family = [] {
        for (const char *f : {"JetBrains Mono", "SF Mono", "Menlo", "Consolas"}) {
            if (QFontDatabase::families().contains(f))
                return QString::fromLatin1(f);
        }
        return QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    }();
    return family;
}

void applyTheme()
{
    using namespace Theme;
    QApplication::setStyle(QStyleFactory::create("Fusion"));
    QPalette p;
    p.setColor(QPalette::Window, panel);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, bg);
    p.setColor(QPalette::AlternateBase, lane);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::PlaceholderText, muted);
    p.setColor(QPalette::Button, raised);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, accent);
    // Amber is the agent's colour only (mockup). Ordinary selection uses a quiet blue-grey,
    // which also tones down Shotcut's start page, drawn in the highlight colour.
    p.setColor(QPalette::Highlight, selection);
    p.setColor(QPalette::HighlightedText, text);
    p.setColor(QPalette::ToolTipBase, raised);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Link, link);
    p.setColor(QPalette::LinkVisited, link);
    p.setColor(QPalette::Light, line2);
    p.setColor(QPalette::Midlight, line);
    p.setColor(QPalette::Mid, line);
    p.setColor(QPalette::Dark, bg);
    p.setColor(QPalette::Shadow, Qt::black);
    p.setColor(QPalette::Disabled, QPalette::Text, faint);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, faint);
    p.setColor(QPalette::Disabled, QPalette::WindowText, faint);
    QApplication::setPalette(p);

    QApplication::setFont(QFont(uiFontFamily(), 13));

    // Window chrome only. Panels draw themselves; this keeps separators thin and quiet.
    qApp->setStyleSheet(QStringLiteral(R"(
        QMainWindow { background: %1; }
        QMainWindow::separator { background: %2; width: 1px; height: 1px; }
        QToolTip { background: %3; color: %4; border: 1px solid %5; padding: 4px 6px; }
        QTabBar::tab { background: transparent; color: %6; padding: 6px 10px; border: 0; }
        QTabBar::tab:selected { background: %3; color: %4; border-radius: 6px; }
        QScrollBar:vertical { background: transparent; width: 10px; }
        QScrollBar::handle:vertical { background: %5; border-radius: 4px; min-height: 24px; }
        QScrollBar:horizontal { background: transparent; height: 10px; }
        QScrollBar::handle:horizontal { background: %5; border-radius: 4px; min-width: 24px; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
        #OneshotTopBar { background: %7; border-bottom: 1px solid %2; }
        #OneshotTopBar QLabel#Logo { font-weight: 700; font-size: 15px; color: %4; }
        #OneshotTopBar QLabel#File { color: %6; font-family: "%8"; font-size: 12px; }
        #OneshotTopBar QLabel#Env { color: %10; background: %9; border-radius: 4px; padding: 1px 6px;
            font-family: "%8"; font-size: 10px; font-weight: 700; }
        #OneshotTopBar QLabel#Meter { color: %6; font-size: 12px; }
        #OneshotTopBar QPushButton#Plan { background: transparent; color: %4; border: 1px solid %5; border-radius: 6px;
            padding: 3px 9px; font-size: 12px; font-weight: 600; }
        #OneshotTopBar QPushButton#Plan:hover { background: %3; }
        #OneshotTopBar QPushButton#Plan[attention="true"] { color: %10; background: %9; border-color: %9; }
        #OneshotTopBar QFrame#Modes { background: %1; border: 1px solid %5; border-radius: 8px; }
        #OneshotTopBar QFrame#Modes QPushButton { background: transparent; color: %6; border: 0;
            border-radius: 6px; padding: 6px 12px; font-size: 12px; font-weight: 500; }
        #OneshotTopBar QFrame#Modes QPushButton:checked { background: %9; color: %10; font-weight: 600; }
        #OneshotTopBar QPushButton#Export { background: %4; color: %1; border: 0; border-radius: 7px;
            padding: 8px 14px; font-size: 12px; font-weight: 600; }
        #OneshotTopBar QProgressBar { background: %2; border: 0; border-radius: 3px; }
        #OneshotTopBar QProgressBar::chunk { background: %11; border-radius: 3px; }
    )")
                            .arg(bg.name(),
                                 line.name(),
                                 raised.name(),
                                 text.name(),
                                 line2.name(),
                                 muted.name(),
                                 panel.name(),
                                 monoFontFamily(),
                                 accent.name())
                            .arg(accentInk.name(), link.name()));
}

} // namespace Oneshot
