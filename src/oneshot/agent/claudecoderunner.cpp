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

#include "claudecoderunner.h"

#include "oneshot/cloud/environment.h"

#include "Logger.h"
#include "oneshot/oneshot.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

namespace Oneshot {

ClaudeCodeRunner::ClaudeCodeRunner(QObject *parent)
    : QObject(parent)
{}

QString ClaudeCodeRunner::executable()
{
    // Developer builds only (local, staging): never in a prod build, which users get.
    if (!Environment::devTools())
        return QString();
#ifdef NDEBUG
    if (qEnvironmentVariableIntValue("ONESHOT_DEV_CLAUDE_CODE") != 1)
        return QString();
#endif
    // Apps started from Finder don't get the shell's PATH, so also look where installers put it.
    // findExecutable also tries .exe/.cmd on Windows (PATHEXT).
    QString path = QStandardPaths::findExecutable("claude");
    const QString home = QDir::homePath();
#ifdef Q_OS_WIN
    const QString appData = qEnvironmentVariable("APPDATA");
    const QStringList candidates{home + "/.local/bin/claude.exe",
                                 home + "/.claude/local/claude.exe",
                                 appData + "/npm/claude.cmd"};
#else
    const QStringList candidates{home + "/.local/bin/claude",
                                 home + "/.claude/local/claude",
                                 QStringLiteral("/opt/homebrew/bin/claude"),
                                 QStringLiteral("/usr/local/bin/claude")};
#endif
    for (const QString &candidate : candidates) {
        if (path.isEmpty() && QFileInfo(candidate).isExecutable())
            path = candidate;
    }
    return path;
}

bool ClaudeCodeRunner::isRunning() const
{
    return m_process && m_process->state() != QProcess::NotRunning;
}

void ClaudeCodeRunner::start(const QString &prompt,
                             const QString &systemPrompt,
                             const QString &sessionId)
{
    stop();
    m_buffer.clear();
    m_result.clear();
    m_error.clear();
    m_gotResult = false;
    m_sessionId = sessionId;

    const QJsonObject mcp{
        {"mcpServers",
         QJsonObject{
             {"oneshot",
              QJsonObject{{"type", "http"},
                          {"url", mcpEndpoint()},
                          {"headers", QJsonObject{{"Authorization", "Bearer " + mcpToken()}}}}}}}};
    QStringList args{"-p",
                     prompt,
                     "--output-format",
                     "stream-json",
                     "--verbose",
                     "--include-partial-messages",
                     // Only this app's tools: no files, no shell.
                     "--tools",
                     "",
                     "--strict-mcp-config",
                     "--mcp-config",
                     QString::fromUtf8(QJsonDocument(mcp).toJson(QJsonDocument::Compact)),
                     "--allowedTools",
                     "mcp__oneshot",
                     "--append-system-prompt",
                     systemPrompt};
    if (!sessionId.isEmpty())
        args << "--resume" << sessionId;

    // Use the developer's claude.ai login: an inherited API key or a parent Claude Code
    // session's variables would take precedence over it.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const QString &key : env.keys()) {
        if (key.startsWith("ANTHROPIC_") || key.startsWith("CLAUDE"))
            env.remove(key);
    }

    m_process = new QProcess(this);
    m_process->setProcessEnvironment(env);
    m_process->setWorkingDirectory(QDir::tempPath());
    m_process->setStandardInputFile(QProcess::nullDevice());
    connect(m_process, &QProcess::readyReadStandardOutput, this, &ClaudeCodeRunner::onReadyRead);
    connect(m_process, &QProcess::finished, this, [this](int code) { onFinished(code); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            emit failed(tr("Couldn't start Claude Code (%1).").arg(executable()));
    });
    LOG_INFO() << "Claude Code (dev): starting turn"
               << (sessionId.isEmpty() ? "new session" : sessionId);
    QString program = executable();
#ifdef Q_OS_WIN
    // npm installs a .cmd shim, which only runs through cmd.exe.
    if (program.endsWith(".cmd", Qt::CaseInsensitive)) {
        args.prepend(program);
        args.prepend("/c");
        program = QStringLiteral("cmd.exe");
    }
#endif
    m_process->start(program, args);
}

void ClaudeCodeRunner::stop()
{
    if (!m_process)
        return;
    m_process->disconnect(this);
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(2000);
    }
    m_process->deleteLater();
    m_process = nullptr;
}

void ClaudeCodeRunner::onReadyRead()
{
    m_buffer += m_process->readAllStandardOutput();
    int nl;
    while ((nl = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(nl).trimmed();
        m_buffer.remove(0, nl + 1);
        const QJsonObject e = QJsonDocument::fromJson(line).object();
        const QString type = e.value("type").toString();
        if (!e.value("session_id").toString().isEmpty())
            m_sessionId = e.value("session_id").toString();
        if (type == QLatin1String("stream_event")) {
            const QJsonObject ev = e.value("event").toObject();
            const QJsonObject delta = ev.value("delta").toObject();
            if (ev.value("type") == QLatin1String("content_block_delta")
                && delta.value("type") == QLatin1String("text_delta"))
                emit textDelta(delta.value("text").toString());
        } else if (type == QLatin1String("result")) {
            m_gotResult = true;
            m_result = e.value("result").toString();
            if (e.value("is_error").toBool()
                || e.value("subtype").toString() != QLatin1String("success"))
                m_error = m_result.isEmpty() ? e.value("subtype").toString() : m_result;
        }
    }
}

void ClaudeCodeRunner::onFinished(int exitCode)
{
    onReadyRead();
    if (!m_error.isEmpty())
        emit failed(tr("Claude Code: %1").arg(m_error));
    else if (m_gotResult)
        emit finished(m_result, m_sessionId);
    else
        emit failed(tr("Claude Code exited (%1): %2")
                        .arg(exitCode)
                        .arg(QString::fromUtf8(m_process->readAllStandardError()).left(300)));
    m_process->deleteLater();
    m_process = nullptr;
}

} // namespace Oneshot
