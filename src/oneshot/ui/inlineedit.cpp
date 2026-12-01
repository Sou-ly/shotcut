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

#include "inlineedit.h"

#include "Logger.h"
#include "oneshot/agent/agentdock.h"
#include "oneshot/gateway/spendgate.h"
#include "oneshot/ui/theme.h"
#include "qmltypes/qmlutilities.h"

#include <QGuiApplication>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWidget>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>

namespace Oneshot {

namespace {
constexpr int kWidth = 520;
}

InlineEdit::InlineEdit(AgentDock *agent, QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint)
    , m_agent(agent)
    , m_qview(new QQuickWidget(QmlUtilities::sharedEngine(), this))
{
    setObjectName("OneshotInlineEdit");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_qview);
    m_qview->setResizeMode(QQuickWidget::SizeRootObjectToView);
    m_qview->setClearColor(Theme::raised);
    m_qview->rootContext()->setContextProperty("inlineEdit", this);
    QDir dir = QmlUtilities::qmlDir();
    dir.cd("views");
    dir.cd("oneshot");
    m_qview->setSource(QUrl::fromLocalFile(dir.absoluteFilePath("inline.qml")));
    for (const auto &e : m_qview->errors())
        LOG_ERROR() << "inline.qml:" << e.toString();
    resize(kWidth, 96);

    connect(m_agent, &AgentDock::inlineStreaming, this, [this](const QString &text) {
        m_reply = text;
        emit changed();
    });
    connect(m_agent, &AgentDock::inlineFinished, this, [this](const QString &reply, bool isError) {
        m_reply = reply;
        m_replyIsError = isError;
        // A turn that changed something is pending (Review): keep or undo it here. The turn
        // ends right after this signal, so decide on the next tick.
        QTimer::singleShot(0, this, [this]() {
            setState(ToolGateway::instance().pendingTurn().isEmpty() ? "message" : "review");
        });
    });
    connect(&SpendGate::instance(), &SpendGate::pendingChanged, this, &InlineEdit::changed);
}

QVariantMap InlineEdit::spendCard() const
{
    return isVisible() ? SpendGate::instance().pending() : QVariantMap();
}

void InlineEdit::setState(const QString &state)
{
    m_state = state;
    emit changed();
}

void InlineEdit::open(const Scope &scope, const QPoint &anchor)
{
    if (m_state == QLatin1String("working")) {
        show();
        raise();
        return;
    }
    m_scope = scope;
    m_reply.clear();
    m_replyIsError = false;
    m_anchor = anchor;
    setState("prompt");
    fitHeight(height());
    show();
    raise();
    activateWindow();
    m_qview->setFocus();
    if (auto *root = m_qview->rootObject())
        QMetaObject::invokeMethod(root, "focusPrompt");
}

void InlineEdit::fitHeight(int h)
{
    // Sit just above the anchor, inside the screen.
    const QRect screen = (QGuiApplication::screenAt(m_anchor) ? QGuiApplication::screenAt(m_anchor)
                                                              : QGuiApplication::primaryScreen())
                             ->availableGeometry();
    const int height = qMax(60, h);
    int x = qBound(screen.left() + 8, m_anchor.x() - kWidth / 2, screen.right() - kWidth - 8);
    int y = qBound(screen.top() + 8, m_anchor.y() - height - 10, screen.bottom() - height - 8);
    setGeometry(x, y, kWidth, height);
}

void InlineEdit::submit(const QString &text)
{
    if (text.trimmed().isEmpty() || m_state == QLatin1String("working"))
        return;
    m_reply.clear();
    setState("working");
    if (!m_agent->runInline(text, m_scope) && m_state == QLatin1String("working")) {
        if (m_reply.isEmpty())
            m_reply = tr("The agent is busy with another turn.");
        m_replyIsError = true;
        setState("message");
    }
}

void InlineEdit::accept()
{
    ToolGateway::instance().acceptPending();
    dismiss();
}

void InlineEdit::reject()
{
    QString error;
    if (!ToolGateway::instance().rejectPending(&error) && !error.isEmpty()) {
        m_reply = error;
        m_replyIsError = true;
        setState("message");
        return;
    }
    dismiss();
}

void InlineEdit::dismiss()
{
    if (m_state == QLatin1String("working"))
        return; // the turn keeps running; its result lands in the agent panel's review bar
    hide();
    setState("prompt");
}

void InlineEdit::answerSpend(int id, bool approved)
{
    SpendGate::instance().respond(id, approved);
}

} // namespace Oneshot
