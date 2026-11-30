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

#ifndef ONESHOT_MEDIADOCK_H
#define ONESHOT_MEDIADOCK_H

#include <QDockWidget>
#include <QHash>
#include <QStringList>
#include <QVariantList>

class QQuickWidget;
class QTimer;

namespace Oneshot {

// The left panel from the mockup: Media / References / Generated.
//   Media:      files on the timeline plus files imported here
//   References: <project>/references/ (inputs you give the AI)
//   Generated:  <project>/generated/ (AI results, with provenance), plus jobs in flight
// QML: src/qml/views/oneshot/media.qml.
class MediaDock : public QDockWidget
{
    Q_OBJECT
    Q_PROPERTY(QVariantList media READ media NOTIFY changed)
    Q_PROPERTY(QVariantList references READ references NOTIFY changed)
    Q_PROPERTY(QVariantList generated READ generated NOTIFY changed)
    Q_PROPERTY(QString footer READ footer NOTIFY changed)

public:
    explicit MediaDock(QWidget *parent = nullptr);

    QVariantList media() const { return m_media; }
    QVariantList references() const { return m_references; }
    QVariantList generated() const { return m_generated; }
    QString footer() const { return m_footer; }

    // Where references/ and generated/ live: next to the project, or ~/Movies/Oneshot.
    static QString projectDir();

    Q_INVOKABLE void preview(const QString &path);
    Q_INVOKABLE void addToTimeline(const QString &path);
    Q_INVOKABLE void importFiles();
    Q_INVOKABLE void reveal(const QString &path);

signals:
    void changed();

private:
    void refresh();
    QVariantMap item(const QString &path, const QString &note, bool ai);
    double durationOf(const QString &path);
    QString thumbnailFor(const QString &path);

    QQuickWidget *m_qview;
    QTimer *m_debounce;
    QStringList m_imported;
    QHash<QString, double> m_durations;
    QHash<QString, QVariantMap> m_jobs; // generation key → {kind, prompt, status, progress}
    QVariantList m_media, m_references, m_generated;
    QString m_footer;
};

} // namespace Oneshot

#endif // ONESHOT_MEDIADOCK_H
