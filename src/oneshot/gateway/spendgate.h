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

#ifndef ONESHOT_SPENDGATE_H
#define ONESHOT_SPENDGATE_H

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QVariantMap>

class QEventLoop;

namespace Oneshot {

// The one hard rule of storyboard-first generation (docs/decisions.md): nothing paid runs
// without either fitting under the user's auto-approve threshold or an explicit approval.
// Every tool that generates asks here first, whoever is driving (agent panel, ⌘K, Claude
// Code, MCP). The approval card is shown by the agent panel.
//
// Auto-approve (settings, as a share of the monthly media pool, per request):
//   oneshot/spendAutoApprove       default 0.02  (Ask and Review)
//   oneshot/spendOneshotBudget     default 0.10  (Oneshot mode)
// Overage (pay-as-you-go) is never auto-approved.
class SpendGate : public QObject
{
    Q_OBJECT

public:
    static SpendGate &instance();

    // Gets a quote for `requests` and decides; may wait for the user. Runs a local event
    // loop while waiting, so the UI stays live. Returns true to go ahead; otherwise *why.
    bool approve(const QString &actor,
                 const QString &summary,
                 const QJsonArray &requests,
                 QString *why);

    // The card waiting for an answer (empty when none): {id, actor, summary, detail, overage}.
    QVariantMap pending() const { return m_pending; }
    void respond(int id, bool approved);

signals:
    void pendingChanged();

private:
    explicit SpendGate(QObject *parent = nullptr);
    static QString describe(const QJsonObject &quote);

    QVariantMap m_pending;
    QEventLoop *m_wait = nullptr;
    bool m_answer = false;
    int m_nextId = 0;
};

} // namespace Oneshot

#endif // ONESHOT_SPENDGATE_H
