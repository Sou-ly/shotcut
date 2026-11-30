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

#ifndef ONESHOT_STORYBOARD_H
#define ONESHOT_STORYBOARD_H

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>

namespace Oneshot {

class ToolGateway;

// One shot of a generated sequence, cheapest step first (docs/decisions.md, "Storyboard-first
// generation"): planned → keyframed → drafted → final.
struct Shot
{
    QString id;     // "s1", "s2", ...
    QString title;
    QString prompt; // what happens in the shot
    double duration = 4;
    QString keyframeStart; // chosen first frame (image path)
    QString keyframeEnd;   // optional last frame
    QString reference;     // optional baseline video (Blender render, phone clip): motion_reference
    QJsonArray takes;      // [{path, quality}]
    int chosenTake = -1;

    QString status() const;
    QJsonObject toJson() const;
    static Shot fromJson(const QJsonObject &o);
};

// The storyboard of the open project: an ordered list of shots, saved in
// <project>/.oneshot/storyboard.json, and shown on a "Storyboard" video track where each shot
// is a title card, then its keyframe (the animatic), then its chosen take. A shot's clip is
// found by its "oneshot:shot" property, so it survives undo and reloads.
// Tools (via the gateway): create_storyboard, update_shot, generate_keyframe, set_reference,
// generate_shot, choose_take. The paid ones go through the spend gate.
class Storyboard : public QObject
{
    Q_OBJECT

public:
    static Storyboard &instance();

    QList<Shot> shots();
    const Shot *shot(const QString &id);
    QString selectedShot() const { return m_selected; }
    bool isLayingOut() const { return m_layingOut; }
    void selectShot(const QString &id);
    // A compact summary for the agent's context ("storyboard": [...]); empty without shots.
    QJsonArray summary();
    // Shots for the UI: id, title, prompt, duration, status, thumb, takes, chosen, reference.
    QVariantList cards();

    void registerTools(ToolGateway &gateway);

signals:
    void changed();
    // Paid work in flight: "keyframe" / "draft" / "final" per shot id (empty when done).
    void busyChanged(const QString &shotId, const QString &what);

private:
    explicit Storyboard(QObject *parent = nullptr);
    void ensureLoaded();
    void save();
    QString filePath() const;
    Shot *find(const QString &id);
    // Puts every shot's clip on the Storyboard track (one undo step).
    void layout(const QString &why);
    QString clipXmlFor(const Shot &shot) const;

    QList<Shot> m_shots;
    QString m_loadedFrom;
    QString m_selected;
    bool m_layingOut = false;
};

} // namespace Oneshot

#endif // ONESHOT_STORYBOARD_H
