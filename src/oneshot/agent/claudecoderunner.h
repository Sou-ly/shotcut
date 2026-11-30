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

#ifndef ONESHOT_CLAUDECODERUNNER_H
#define ONESHOT_CLAUDECODERUNNER_H

#include <QObject>
#include <QString>

class QProcess;

namespace Oneshot {

// DEVELOPMENT ONLY. Runs the developer's own Claude Code (`claude -p`, signed in with their
// claude.ai subscription) as the agent, connected to this app's MCP tools and nothing else.
// For testing on your own machine: Anthropic does not allow third-party products to offer
// claude.ai login, so this never ships to users (they use Oneshot Cloud through the API).
// Available in debug builds, or when ONESHOT_DEV_CLAUDE_CODE=1.
class ClaudeCodeRunner : public QObject
{
    Q_OBJECT

public:
    explicit ClaudeCodeRunner(QObject *parent = nullptr);

    // Path to the `claude` binary, or empty when not installed / not a dev build.
    static QString executable();

    // Runs one turn. `sessionId` continues an earlier conversation (empty starts a new one).
    void start(const QString &prompt, const QString &systemPrompt, const QString &sessionId);
    void stop();
    bool isRunning() const;

signals:
    void textDelta(const QString &text);
    void finished(const QString &text, const QString &sessionId);
    void failed(const QString &message);

private:
    void onReadyRead();
    void onFinished(int exitCode);

    QProcess *m_process = nullptr;
    QByteArray m_buffer;
    QString m_sessionId;
    QString m_result;
    QString m_error;
    bool m_gotResult = false;
};

} // namespace Oneshot

#endif // ONESHOT_CLAUDECODERUNNER_H
