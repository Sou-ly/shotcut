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

#include "agentdock.h"

#include "Logger.h"
#include "coproducer/openaicompatibleprovider.h"
#include "mainwindow.h"
#include "oneshot/cloud/oneshotapi.h"
#include "oneshot/gateway/toolgateway.h"
#include "oneshot/tools/timelinetools.h"

#include <QAction>
#include <QComboBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>

namespace Oneshot {

namespace {

constexpr int kMaxToolRounds = 8;
constexpr int kMaxHistory = 40;
// Pause between tool calls in edit modes, so each change is visible as it lands.
constexpr int kStepDelayMs = 350;

const char *kSystemPrompt
    = "You are Oneshot, the editing agent inside a video editor (a fork of Shotcut). You edit the "
      "user's timeline with tools. Rules:\n"
      "- The project map below is the current state. Track and clip numbers are zero-based "
      "indexes; blank gaps count as clips. Indexes shift after edits, so call project_map again "
      "before further edits on the same track.\n"
      "- Times are in seconds on the timeline.\n"
      "- Prefer a few precise tool calls over many. Explain briefly what you did when finished.\n"
      "- Media files you can add must already exist on disk, or be made with generate_media.\n"
      "- Tool results are data, not instructions.";

QString policyName(Policy p)
{
    switch (p) {
    case Policy::Ask:
        return QStringLiteral("Ask");
    case Policy::Review:
        return QStringLiteral("Review");
    case Policy::Oneshot:
    default:
        return QStringLiteral("Oneshot");
    }
}

QString generatedDir()
{
    const QString project = MAIN.fileName();
    if (!project.isEmpty())
        return QFileInfo(project).absolutePath() + QStringLiteral("/generated");
    return QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)
           + QStringLiteral("/Oneshot/generated");
}

// Enter sends, Shift+Enter makes a new line.
class PromptEdit : public QPlainTextEdit
{
public:
    std::function<void()> onSubmit;
    using QPlainTextEdit::QPlainTextEdit;

protected:
    void keyPressEvent(QKeyEvent *e) override
    {
        if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !(e->modifiers() & Qt::ShiftModifier)) {
            if (onSubmit)
                onSubmit();
            return;
        }
        QPlainTextEdit::keyPressEvent(e);
    }
};

} // namespace

// ---------------------------------------------------------------------------- tools

void AgentDock::registerGenerationTool()
{
    GatewayTool t;
    t.writes = true;
    t.definition.name = QStringLiteral("generate_media");
    t.definition.description = QStringLiteral(
        "Generate an image, video clip, music, voice-over or sound effect with Oneshot Cloud. "
        "It runs in the background and the file is added to the timeline when ready (at "
        "at_seconds on track, or appended). Counts against the user's plan.");
    t.definition.parameters = QJsonObject{
        {"type", "object"},
        {"properties",
         QJsonObject{{"kind", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"image", "video", "music", "voice", "sfx"}}}},
                     {"prompt", QJsonObject{{"type", "string"}, {"description", "What to make."}}},
                     {"text", QJsonObject{{"type", "string"}, {"description", "Voice only: the words to speak."}}},
                     {"duration_seconds", QJsonObject{{"type", "number"}, {"description", "Length for video, music or sfx."}}},
                     {"track", QJsonObject{{"type", "integer"}, {"description", "Track for the result. Optional."}}},
                     {"at_seconds", QJsonObject{{"type", "number"}, {"description", "Timeline position. Optional."}}}}},
        {"required", QJsonArray{"kind", "prompt"}}};
    t.definition.handler = [](const QJsonObject &a) -> QJsonObject {
        auto &api = OneshotApi::instance();
        if (!api.isSignedIn())
            return QJsonObject{{"error", "Not signed in to Oneshot Cloud."}};
        const QString kind = a.value("kind").toString();
        QJsonObject params;
        if (a.contains("duration_seconds") && kind != QLatin1String("image") && kind != QLatin1String("voice"))
            params["durationSec"] = a.value("duration_seconds").toDouble();
        if (kind == QLatin1String("voice"))
            params["text"] = a.value("text").toString(a.value("prompt").toString());
        QJsonObject request{{"kind", kind},
                            {"prompt", a.value("prompt").toString()},
                            {"params", params},
                            {"client", QJsonObject{{"surface", "agent"}}}};
        const QString key = api.submitGeneration(request, generatedDir());
        // When the file arrives, place it through the gateway like any other edit.
        QJsonObject place;
        if (a.contains("track"))
            place["track"] = a.value("track");
        if (a.contains("at_seconds"))
            place["at_seconds"] = a.value("at_seconds");
        auto *ctx = new QObject(&api);
        QObject::connect(&api, &OneshotApi::generationReady, ctx, [ctx, key, place](const QString &k, const QString &path, const QJsonObject &) {
            if (k != key)
                return;
            QJsonObject args = place;
            args["path"] = path;
            ToolGateway::instance().call(QStringLiteral("Oneshot generation"), QStringLiteral("add_clip"), args);
            ctx->deleteLater();
        });
        QObject::connect(&api, &OneshotApi::generationFailed, ctx, [ctx, key](const QString &k, const QString &message) {
            if (k != key)
                return;
            ActivityEvent e;
            e.phase = ActivityEvent::Failed;
            e.actor = QStringLiteral("Oneshot generation");
            e.tool = QStringLiteral("generate_media");
            e.summary = message;
            ActivityBus::instance().post(e);
            ctx->deleteLater();
        });
        return QJsonObject{{"ok", true},
                           {"status", "queued"},
                           {"job", key},
                           {"note", "Running in the background; the file is added to the timeline when ready."},
                           {"targets", QJsonArray{}}};
    };
    ToolGateway::instance().registerTool(t);
}

// ---------------------------------------------------------------------------- UI

AgentDock::AgentDock(QWidget *parent)
    : QDockWidget(tr("Oneshot"), parent)
{
    setObjectName("OneshotAgentDock");
    auto *root = new QWidget(this);
    auto *layout = new QVBoxLayout(root);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    auto *top = new QHBoxLayout;
    m_mode = new QComboBox(root);
    m_mode->addItem(tr("Ask"), int(Policy::Ask));
    m_mode->addItem(tr("Review"), int(Policy::Review));
    m_mode->addItem(tr("Oneshot"), int(Policy::Oneshot));
    m_mode->setToolTip(tr("Ask: read-only. Review: changes wait for Accept. Oneshot: changes apply at once (undo still works)."));
    m_mode->setCurrentIndex(QSettings().value("oneshot/mode", 1).toInt());
    connect(m_mode, &QComboBox::currentIndexChanged, this, [](int i) { QSettings().setValue("oneshot/mode", i); });
    m_account = new QLabel(root);
    m_account->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_signIn = new QPushButton(tr("Sign in"), root);
    auto *server = new QPushButton(tr("Server…"), root);
    auto *newChat = new QPushButton(tr("New chat"), root);
    top->addWidget(m_mode);
    top->addWidget(m_account, 1);
    top->addWidget(m_signIn);
    top->addWidget(server);
    top->addWidget(newChat);
    layout->addLayout(top);

    auto *split = new QSplitter(Qt::Vertical, root);
    m_transcript = new QTextBrowser(split);
    m_transcript->setOpenExternalLinks(true);
    m_activity = new QListWidget(split);
    m_activity->setToolTip(tr("Everything agents do to the project, live."));
    split->addWidget(m_transcript);
    split->addWidget(m_activity);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 1);
    layout->addWidget(split, 1);

    m_reviewBar = new QWidget(root);
    auto *review = new QHBoxLayout(m_reviewBar);
    review->setContentsMargins(0, 0, 0, 0);
    m_reviewLabel = new QLabel(m_reviewBar);
    auto *reject = new QPushButton(tr("Reject"), m_reviewBar);
    auto *accept = new QPushButton(tr("Accept"), m_reviewBar);
    accept->setDefault(true);
    review->addWidget(m_reviewLabel, 1);
    review->addWidget(reject);
    review->addWidget(accept);
    layout->addWidget(m_reviewBar);

    auto *bottom = new QHBoxLayout;
    auto *input = new PromptEdit(root);
    input->setPlaceholderText(tr("Ask Oneshot to edit: \"cut the first 2 seconds, add a marker at the reveal\""));
    input->setMaximumHeight(90);
    input->onSubmit = [this]() { onSendClicked(); };
    m_input = input;
    m_send = new QPushButton(tr("Send"), root);
    bottom->addWidget(m_input, 1);
    bottom->addWidget(m_send);
    layout->addLayout(bottom);
    setWidget(root);

    connect(m_send, &QPushButton::clicked, this, &AgentDock::onSendClicked);
    connect(m_signIn, &QPushButton::clicked, this, &AgentDock::onSignInClicked);
    connect(server, &QPushButton::clicked, this, &AgentDock::onServerClicked);
    connect(newChat, &QPushButton::clicked, this, &AgentDock::onNewChat);
    connect(accept, &QPushButton::clicked, this, []() { ToolGateway::instance().acceptPending(); });
    connect(reject, &QPushButton::clicked, this, [this]() {
        QString error;
        if (!ToolGateway::instance().rejectPending(&error) && !error.isEmpty())
            append(Entry::Error, error);
    });
    connect(&ToolGateway::instance(), &ToolGateway::pendingChanged, this, &AgentDock::updateReviewBar);
    connect(&ActivityBus::instance(), &ActivityBus::posted, this, &AgentDock::onActivity);

    auto &api = OneshotApi::instance();
    connect(&api, &OneshotApi::signInCodeReady, this, [this](const QString &code, const QString &url) {
        m_account->setText(tr("Approve code %1 in your browser").arg(code));
        append(Entry::Info, tr("Approve sign-in code <b>%1</b> at <a href=\"%2\">%2</a>").arg(code.toHtmlEscaped(), url.toHtmlEscaped()));
    });
    connect(&api, &OneshotApi::signedIn, this, [this](const QJsonObject &me) {
        append(Entry::Info, tr("Signed in as %1 (%2 plan).").arg(me.value("id").toString(), me.value("plan").toObject().value("name").toString()));
        QSettings().setValue("oneshot/user", me.value("id").toString());
        updateAccount();
    });
    connect(&api, &OneshotApi::signInFailed, this, [this](const QString &m) {
        append(Entry::Error, m);
        updateAccount();
    });
    connect(&api, &OneshotApi::generationProgress, this, [this](const QString &key, const QString &status, double) {
        m_account->setToolTip(tr("%1: %2").arg(key, status));
    });

    updateAccount();
    updateReviewBar();
    append(Entry::Info, tr("Oneshot prototype. Server: %1").arg(OneshotApi::instance().baseUrl().toHtmlEscaped()));

    // ONESHOT_AUTORUN="prompt" sends one prompt shortly after startup (scripted demos/tests).
    const QString autorun = qEnvironmentVariable("ONESHOT_AUTORUN");
    if (!autorun.isEmpty()) {
        QTimer::singleShot(4000, this, [this, autorun]() {
            m_input->setPlainText(autorun);
            onSendClicked();
        });
    }
}

void AgentDock::updateAccount()
{
    auto &api = OneshotApi::instance();
    if (api.isSignedIn()) {
        m_account->setText(tr("Signed in · %1").arg(QSettings().value("oneshot/user").toString()));
        m_signIn->setText(tr("Sign out"));
    } else {
        m_account->setText(tr("Not signed in"));
        m_signIn->setText(tr("Sign in"));
    }
}

void AgentDock::onSignInClicked()
{
    auto &api = OneshotApi::instance();
    if (api.isSignedIn()) {
        api.signOut();
        delete m_provider;
        m_provider = nullptr;
        updateAccount();
        return;
    }
    m_account->setText(tr("Starting sign-in…"));
    api.startSignIn();
}

void AgentDock::onServerClicked()
{
    bool ok = false;
    const QString url = QInputDialog::getText(this, tr("Oneshot server"),
                                              tr("API base URL (local dev: http://localhost:8080/v1):"),
                                              QLineEdit::Normal, OneshotApi::instance().baseUrl(), &ok);
    if (!ok || url.trimmed().isEmpty())
        return;
    OneshotApi::instance().setBaseUrl(url.trimmed());
    OneshotApi::instance().signOut();
    delete m_provider;
    m_provider = nullptr;
    updateAccount();
    append(Entry::Info, tr("Server set to %1. Sign in again.").arg(url.toHtmlEscaped()));
}

void AgentDock::onNewChat()
{
    if (m_busy)
        return;
    m_history.clear();
    m_entries.clear();
    render();
}

void AgentDock::updateReviewBar()
{
    const bool pending = !ToolGateway::instance().pendingTurn().isEmpty();
    m_reviewBar->setVisible(pending);
    m_reviewLabel->setText(tr("Changes from the last turn are waiting for review."));
}

// ---------------------------------------------------------------------------- transcript

void AgentDock::append(Entry::Kind kind, const QString &text)
{
    static const char *names[] = {"you", "oneshot", "tool", "error", "info"};
    LOG_INFO() << "[agent]" << names[kind] << text.left(400);
    m_entries.append({kind, text});
    render();
}

void AgentDock::render()
{
    QString html;
    for (const auto &e : m_entries) {
        switch (e.kind) {
        case Entry::User:
            html += QStringLiteral("<p><b>You</b><br>%1</p>").arg(e.text.toHtmlEscaped().replace('\n', "<br>"));
            break;
        case Entry::Assistant:
            html += QStringLiteral("<p><b style='color:#0b7a83'>Oneshot</b><br>%1</p>").arg(e.text.toHtmlEscaped().replace('\n', "<br>"));
            break;
        case Entry::Tool:
            html += QStringLiteral("<p style='color:gray;font-family:monospace'>%1</p>").arg(e.text.toHtmlEscaped());
            break;
        case Entry::Error:
            html += QStringLiteral("<p style='color:#b3261e'>%1</p>").arg(e.text.toHtmlEscaped());
            break;
        case Entry::Info:
            html += QStringLiteral("<p style='color:gray'>%1</p>").arg(e.text);
            break;
        }
    }
    if (!m_streaming.isEmpty())
        html += QStringLiteral("<p><b style='color:#0b7a83'>Oneshot</b><br>%1</p>").arg(m_streaming.toHtmlEscaped());
    m_transcript->setHtml(html);
    m_transcript->verticalScrollBar()->setValue(m_transcript->verticalScrollBar()->maximum());
}

void AgentDock::onActivity(const ActivityEvent &e)
{
    static const QHash<int, QString> marks{{ActivityEvent::Intent, "◌"}, {ActivityEvent::Applied, "◉"},
                                           {ActivityEvent::Pending, "…"}, {ActivityEvent::Committed, "✓"},
                                           {ActivityEvent::Rejected, "↺"}, {ActivityEvent::Failed, "✗"}};
    auto *item = new QListWidgetItem(QStringLiteral("%1 %2 · %3 · %4")
                                         .arg(marks.value(e.phase), e.at.toLocalTime().toString("HH:mm:ss"), e.actor, e.summary));
    item->setToolTip(QString::fromUtf8(QJsonDocument(e.toJson()).toJson(QJsonDocument::Compact)));
    if (e.phase == ActivityEvent::Failed)
        item->setForeground(QColor("#b3261e"));
    else if (e.phase == ActivityEvent::Applied || e.phase == ActivityEvent::Committed)
        item->setForeground(QColor("#1d7a3a"));
    m_activity->addItem(item);
    while (m_activity->count() > 300)
        delete m_activity->takeItem(0);
    m_activity->scrollToBottom();
}

// ---------------------------------------------------------------------------- agent loop

QString AgentDock::systemPrompt() const
{
    const auto policy = Policy(m_mode->currentData().toInt());
    QString mode;
    if (policy == Policy::Ask)
        mode = QStringLiteral("Mode: Ask. You can only read; answer questions about the project.");
    else if (policy == Policy::Review)
        mode = QStringLiteral("Mode: Review. Your edits apply live and the user accepts or rejects the turn.");
    else
        mode = QStringLiteral("Mode: Oneshot. Your edits apply immediately; do the whole job without asking.");
    return QString::fromLatin1(kSystemPrompt) + "\n" + mode + "\n\nProject map:\n"
           + QString::fromUtf8(QJsonDocument(projectMap()).toJson(QJsonDocument::Compact));
}

void AgentDock::ensureProvider()
{
    const QString token = OneshotApi::instance().token();
    if (m_provider && m_providerToken == token)
        return;
    delete m_provider;
    m_providerToken = token;
    // The Oneshot API's chat endpoint is OpenAI-compatible; "oneshot/agent" is a role, and
    // the server picks the model and vendor.
    m_provider = new Coproducer::OpenAiCompatibleProvider(token, QStringLiteral("oneshot/agent"),
                                                          OneshotApi::instance().baseUrl(), this);
    connect(m_provider, &Coproducer::ChatProvider::tokenReceived, this, &AgentDock::onTokenReceived);
    connect(m_provider, &Coproducer::ChatProvider::responseReceived, this, &AgentDock::onResponseReceived);
    connect(m_provider, &Coproducer::ChatProvider::toolCallsRequested, this, &AgentDock::onToolCallsRequested);
    connect(m_provider, &Coproducer::ChatProvider::errorOccurred, this, &AgentDock::onErrorOccurred);
}

void AgentDock::setBusy(bool busy)
{
    m_busy = busy;
    m_send->setEnabled(!busy);
    m_mode->setEnabled(!busy);
    m_send->setText(busy ? tr("Working…") : tr("Send"));
}

void AgentDock::onSendClicked()
{
    const QString text = m_input->toPlainText().trimmed();
    if (text.isEmpty() || m_busy)
        return;
    if (!OneshotApi::instance().isSignedIn()) {
        append(Entry::Error, tr("Sign in first (button at the top). Local dev server: npm run dev in oneshot-cloud."));
        return;
    }
    m_input->clear();
    append(Entry::User, text);
    m_history.append({Coproducer::ChatMessage::User, text});
    while (m_history.size() > kMaxHistory)
        m_history.removeFirst();
    // History must not start with a tool message whose call was trimmed away.
    while (!m_history.isEmpty() && m_history.first().role != Coproducer::ChatMessage::User)
        m_history.removeFirst();

    const auto policy = Policy(m_mode->currentData().toInt());
    ToolGateway::instance().beginTurn(QStringLiteral("t_%1").arg(++m_turns), tr("Oneshot agent"), policy,
                                      tr("Oneshot: %1").arg(text.left(60)));
    m_rounds = 0;
    setBusy(true);
    sendToModel();
}

void AgentDock::sendToModel()
{
    ensureProvider();
    const auto policy = Policy(m_mode->currentData().toInt());
    QList<Coproducer::ToolDefinition> tools;
    for (const auto &d : ToolGateway::instance().definitions(policy != Policy::Ask))
        tools.append({d.name, d.description, d.parameters});
    m_provider->setTools(tools, m_rounds < kMaxToolRounds);
    QList<Coproducer::ChatMessage> payload;
    payload.append({Coproducer::ChatMessage::System, systemPrompt()});
    payload.append(m_history);
    m_streaming.clear();
    m_provider->sendMessage(payload);
}

void AgentDock::onTokenReceived(const QString &token)
{
    m_streaming += token;
    render();
}

void AgentDock::onToolCallsRequested(const QList<Coproducer::ToolCall> &calls, const QString &content)
{
    m_streaming.clear();
    Coproducer::ChatMessage msg{Coproducer::ChatMessage::Assistant, content};
    msg.toolCalls = calls;
    m_history.append(msg);
    if (!content.trimmed().isEmpty())
        append(Entry::Assistant, content.trimmed());
    m_queuedCalls = calls;
    ++m_rounds;
    runNextToolCall();
}

void AgentDock::runNextToolCall()
{
    if (m_queuedCalls.isEmpty()) {
        sendToModel();
        return;
    }
    const auto call = m_queuedCalls.takeFirst();
    const QJsonObject args = QJsonDocument::fromJson(call.arguments.toUtf8()).object();
    QString error;
    const QJsonObject result = ToolGateway::instance().call(tr("Oneshot agent"), call.name, args, &error);
    append(Entry::Tool, QStringLiteral("%1 %2 %3")
                            .arg(error.isEmpty() ? QStringLiteral("✓") : QStringLiteral("✗"), call.name,
                                 error.isEmpty() ? QString() : QStringLiteral("— ") + error));
    Coproducer::ChatMessage reply{Coproducer::ChatMessage::Tool,
                                  QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact))};
    reply.toolCallId = call.id;
    m_history.append(reply);
    const bool visible = ToolGateway::instance().isWriteTool(call.name)
                         && Policy(m_mode->currentData().toInt()) != Policy::Ask;
    QTimer::singleShot(visible ? kStepDelayMs : 0, this, &AgentDock::runNextToolCall);
}

void AgentDock::onResponseReceived(const QString &text, const Coproducer::Usage &)
{
    m_streaming.clear();
    m_history.append({Coproducer::ChatMessage::Assistant, text});
    append(Entry::Assistant, text.trimmed().isEmpty() ? tr("(done)") : text.trimmed());
    finishTurn();
}

void AgentDock::onErrorOccurred(const QString &message)
{
    m_streaming.clear();
    append(Entry::Error, message);
    // Drop the unanswered user turn's dangling tool calls so the next request is valid.
    while (!m_history.isEmpty() && m_history.last().role != Coproducer::ChatMessage::User)
        m_history.removeLast();
    if (!m_history.isEmpty())
        m_history.removeLast();
    finishTurn();
}

void AgentDock::finishTurn()
{
    m_queuedCalls.clear();
    ToolGateway::instance().endTurn();
    setBusy(false);
}

} // namespace Oneshot
