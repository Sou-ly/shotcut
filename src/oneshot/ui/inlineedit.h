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

#ifndef ONESHOT_INLINEEDIT_H
#define ONESHOT_INLINEEDIT_H

#include "oneshot/gateway/toolgateway.h"

#include <QVariantMap>
#include <QWidget>

class QQuickWidget;

namespace Oneshot {

class AgentDock;

// The ⌘K box (Cursor's inline edit, for video): a small floating prompt anchored to the
// timeline, limited to the selection. States: "prompt" → "working" → "review" (the change is
// live and pending; ⌘↵ keeps it, Esc undoes it) or "message" (nothing changed).
// UI: src/qml/views/oneshot/inline.qml.
class InlineEdit : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(QString scopeLabel READ scopeLabel NOTIFY changed)
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString reply READ reply NOTIFY changed)
    Q_PROPERTY(bool replyIsError READ replyIsError NOTIFY changed)
    Q_PROPERTY(QVariantMap spendCard READ spendCard NOTIFY changed)

public:
    InlineEdit(AgentDock *agent, QWidget *parent);

    // Opens for `scope`, near `anchor` (global position, e.g. above the selected clip).
    void open(const Scope &scope, const QPoint &anchor);

    QString scopeLabel() const { return m_scope.label; }
    QString state() const { return m_state; }
    QString reply() const { return m_reply; }
    bool replyIsError() const { return m_replyIsError; }
    QVariantMap spendCard() const;

    Q_INVOKABLE void submit(const QString &text);
    Q_INVOKABLE void accept();
    Q_INVOKABLE void reject();
    Q_INVOKABLE void dismiss();
    Q_INVOKABLE void answerSpend(int id, bool approved);
    Q_INVOKABLE void fitHeight(int height);

signals:
    void changed();

private:
    void setState(const QString &state);

    AgentDock *m_agent;
    QQuickWidget *m_qview;
    Scope m_scope;
    QString m_state = "prompt";
    QString m_reply;
    bool m_replyIsError = false;
    QPoint m_anchor;
};

} // namespace Oneshot

#endif // ONESHOT_INLINEEDIT_H
