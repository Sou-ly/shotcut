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

#ifndef ONESHOT_AGENTDOCK_H
#define ONESHOT_AGENTDOCK_H

#include "coproducer/chatprovider.h"
#include "oneshot/gateway/activitybus.h"
#include "oneshot/gateway/toolgateway.h"

#include <QDockWidget>
#include <QList>
#include <QVariantList>

namespace Oneshot {
class ClaudeCodeRunner;
}

class QQuickWidget;

namespace Oneshot {

// The global agent panel (Cursor's chat panel, for video): one conversation that knows the
// whole project. The UI is QML (src/qml/views/oneshot/agent.qml, laid out like the mockup);
// this class runs the agent loop and exposes plain lists for the QML to draw.
// Every edit goes through the ToolGateway, so it is undoable and shows up live.
class AgentDock : public QDockWidget
{
    Q_OBJECT
    Q_PROPERTY(QVariantList messages READ messages NOTIFY changed)
    Q_PROPERTY(QString streaming READ streaming NOTIFY changed)
    Q_PROPERTY(QVariantList plan READ plan NOTIFY changed)
    Q_PROPERTY(QVariantList activity READ activity NOTIFY changed)
    Q_PROPERTY(QVariantList mentions READ mentions NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(int turn READ turn NOTIFY changed)
    Q_PROPERTY(QString model READ model NOTIFY changed)
    // Licence attribution for the agent's model ("Built with Muse Spark Open"), shown under the composer.
    Q_PROPERTY(QString modelAttribution READ modelAttribution NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool signedIn READ signedIn NOTIFY changed)
    Q_PROPERTY(QString account READ account NOTIFY changed)
    Q_PROPERTY(QString signInCode READ signInCode NOTIFY changed)
    Q_PROPERTY(QString server READ server NOTIFY changed)
    Q_PROPERTY(bool devTools READ devTools CONSTANT)
    // Account popup: GET /me, the plans, GET /me/usage, and the last billing notice.
    Q_PROPERTY(QVariantMap me READ me NOTIFY accountChanged)
    Q_PROPERTY(QVariantList plans READ plans NOTIFY accountChanged)
    Q_PROPERTY(QVariantMap usageInfo READ usageInfo NOTIFY accountChanged)
    Q_PROPERTY(bool billingAvailable READ billingAvailable NOTIFY accountChanged)
    Q_PROPERTY(QString billingNote READ billingNote NOTIFY accountChanged)
    Q_PROPERTY(bool billingNoteIsError READ billingNoteIsError NOTIFY accountChanged)
    Q_PROPERTY(bool pending READ pending NOTIFY changed)
    Q_PROPERTY(int changes READ changes NOTIFY changed)
    Q_PROPERTY(int mode READ mode NOTIFY changed)
    // Who drives the editor: "cloud" (Oneshot API; what users get) or, in development only,
    // "claude-code" (the developer's own Claude Code subscription, see ClaudeCodeRunner).
    Q_PROPERTY(QString backend READ backend NOTIFY changed)
    Q_PROPERTY(bool canChat READ canChat NOTIFY changed)
    Q_PROPERTY(bool claudeCodeAvailable READ claudeCodeAvailable CONSTANT)
    // A generation waiting for the user's OK (SpendGate): {id, actor, summary, detail, overage}.
    Q_PROPERTY(QVariantMap spendCard READ spendCard NOTIFY changed)

public:
    explicit AgentDock(QWidget *parent = nullptr);

    // Registers generate_media and update_plan on the gateway.
    static void registerAgentTools();

    QVariantList messages() const { return m_messages; }
    QString streaming() const { return m_streaming; }
    QVariantList plan() const { return m_plan; }
    QVariantList activity() const { return m_activity; }
    QVariantList mentions() const;
    QString title() const { return m_title; }
    int turn() const { return m_turns; }
    QString model() const;
    QString modelAttribution() const
    {
        return backend() == QLatin1String("claude-code") ? QString() : m_attribution;
    }
    bool busy() const { return m_busy; }
    bool signedIn() const;
    QString account() const;
    QString signInCode() const { return m_signInCode; }
    QString server() const;
    bool devTools() const;
    bool pending() const;
    int changes() const { return m_changes; }
    int mode() const;
    QString backend() const;
    bool canChat() const;
    bool claudeCodeAvailable() const;
    QVariantMap spendCard() const;

    Q_INVOKABLE void send(const QString &text);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void signIn();
    Q_INVOKABLE void signOut();
    // Opens the account popup (top bar plan chip, menu, quota errors) and refreshes it.
    Q_INVOKABLE void showAccount();
    Q_INVOKABLE void choosePlan(const QString &planId);
    Q_INVOKABLE void manageBilling();
    Q_INVOKABLE void setOverage(bool enabled, double monthlyLimitUsd);
    QVariantMap me() const { return m_me; }
    QVariantList plans() const { return m_plans; }
    QVariantMap usageInfo() const { return m_usage; }
    bool billingAvailable() const { return !m_billingProvider.isEmpty(); }
    QString billingNote() const { return m_billingNote; }
    bool billingNoteIsError() const { return m_billingNoteIsError; }
    Q_INVOKABLE void setServer(const QString &url);
    Q_INVOKABLE void newChat();
    Q_INVOKABLE void accept();
    Q_INVOKABLE void reject();
    Q_INVOKABLE void setMode(int mode);
    Q_INVOKABLE void setBackend(const QString &backend);
    Q_INVOKABLE void answerSpend(int id, bool approved);

    // ⌘K: one short turn limited to `scope`, with its own fresh conversation (not the panel's).
    // Review policy (Ask stays Ask). Progress and the reply arrive via the inline* signals.
    bool runInline(const QString &text, const Scope &scope);

signals:
    void changed();
    void accountChanged();
    void accountRequested();
    void inlineStreaming(const QString &text);
    void inlineFinished(const QString &reply, bool isError);

private:
    void onActivity(const Oneshot::ActivityEvent &event);
    void onTokenReceived(const QString &token);
    void onResponseReceived(const QString &text, const Coproducer::Usage &usage);
    void onToolCallsRequested(const QList<Coproducer::ToolCall> &calls, const QString &content);
    void onErrorOccurred(const QString &message);
    void ensureProvider();
    void sendToModel();
    void runNextToolCall();
    void finishTurn();
    void sendToClaudeCode(const QString &text);
    QList<Coproducer::ChatMessage> &history() { return m_inline ? m_inlineHistory : m_history; }
    void addMessage(const QString &kind, const QString &text);
    QString systemPrompt() const;
    QString whereLabel(const QJsonArray &targets, const QString &actor) const;

    QQuickWidget *m_qview;
    Coproducer::ChatProvider *m_provider = nullptr;
    QString m_providerToken;
    Coproducer::ChatProvider *m_inlineProvider = nullptr; // role oneshot/inline (fast model)
    QString m_inlineProviderToken;
    bool m_inline = false;
    QList<Coproducer::ChatMessage> m_inlineHistory;
    QString m_inlineScope;
    ClaudeCodeRunner *m_claudeCode = nullptr;
    QString m_claudeSession; // Claude Code session id, so turns continue one conversation
    QList<Coproducer::ChatMessage> m_history; // without the system prompt
    QVariantList m_messages;                  // {kind: user|assistant|error|info, text}
    QVariantList m_plan;                      // {text, status: done|active|todo}
    QVariantList m_activity; // {seq, status: working|done|failed|pending, where, label, detail, job}
    QList<Coproducer::ToolCall> m_queuedCalls;
    QString m_streaming;
    QString m_title;
    QString m_model;
    QString m_attribution;
    QString m_signInCode;
    QVariantMap m_me;
    QVariantList m_plans;
    QVariantMap m_usage;
    QString m_billingProvider;
    QString m_billingNote;
    bool m_billingNoteIsError = false;
    int m_turns = 0;
    int m_rounds = 0;
    int m_changes = 0;
    bool m_busy = false;
    bool m_stopped = false;

    static AgentDock *s_instance;
};

} // namespace Oneshot

#endif // ONESHOT_AGENTDOCK_H
