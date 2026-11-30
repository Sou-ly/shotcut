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

#include <QDockWidget>
#include <QList>

class QComboBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QTextBrowser;

namespace Oneshot {

// The global agent panel (Cursor's chat panel, for video). One conversation that knows
// the whole project. Modes: Ask (read-only), Review (changes stay pending), Oneshot (YOLO).
// Every edit goes through the ToolGateway, so it is undoable and shows up live.
class AgentDock : public QDockWidget
{
    Q_OBJECT

public:
    explicit AgentDock(QWidget *parent = nullptr);

    // Registers generate_media on the gateway (it needs the API client and this panel).
    static void registerGenerationTool();

private slots:
    void onSendClicked();
    void onSignInClicked();
    void onServerClicked();
    void onNewChat();
    void onActivity(const Oneshot::ActivityEvent &event);
    void onTokenReceived(const QString &token);
    void onResponseReceived(const QString &text, const Coproducer::Usage &usage);
    void onToolCallsRequested(const QList<Coproducer::ToolCall> &calls, const QString &content);
    void onErrorOccurred(const QString &message);
    void updateReviewBar();
    void updateAccount();

private:
    struct Entry
    {
        enum Kind { User, Assistant, Tool, Error, Info } kind;
        QString text;
    };

    void ensureProvider();
    void sendToModel();
    void runNextToolCall();
    void finishTurn();
    void setBusy(bool busy);
    void append(Entry::Kind kind, const QString &text);
    void render();
    QString systemPrompt() const;

    QComboBox *m_mode;
    QLabel *m_account;
    QPushButton *m_signIn;
    QTextBrowser *m_transcript;
    QListWidget *m_activity;
    QWidget *m_reviewBar;
    QLabel *m_reviewLabel;
    QPlainTextEdit *m_input;
    QPushButton *m_send;

    Coproducer::ChatProvider *m_provider = nullptr;
    QString m_providerToken;
    QList<Coproducer::ChatMessage> m_history; // user/assistant/tool, without the system prompt
    QList<Entry> m_entries;
    QList<Coproducer::ToolCall> m_queuedCalls;
    QString m_streaming;
    int m_turns = 0;
    int m_rounds = 0;
    bool m_busy = false;
};

} // namespace Oneshot

#endif // ONESHOT_AGENTDOCK_H
