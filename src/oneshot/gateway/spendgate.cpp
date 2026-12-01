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

#include "spendgate.h"

#include "Logger.h"
#include "oneshot/cloud/oneshotapi.h"
#include "oneshot/gateway/toolgateway.h"

#include <QEventLoop>
#include <QMap>
#include <QSettings>
#include <QTimer>

#include <memory>

namespace Oneshot {

namespace {
constexpr int kQuoteTimeoutMs = 20000;
constexpr int kAnswerTimeoutMs = 10 * 60 * 1000;
} // namespace

SpendGate &SpendGate::instance()
{
    static SpendGate gate;
    return gate;
}

SpendGate::SpendGate(QObject *parent)
    : QObject(parent)
{}

// "2 drafts and 1 image · 8 s of video, 1 image · 4% of your monthly media"
QString SpendGate::describe(const QJsonObject &quote)
{
    QMap<QString, double> units;
    int drafts = 0, finals = 0;
    for (const auto &v : quote.value("items").toArray()) {
        const QJsonObject i = v.toObject();
        units[i.value("unit").toString()] += i.value("amount").toDouble();
        (i.value("quality").toString() == QLatin1String("draft") ? drafts : finals)++;
    }
    QStringList parts;
    for (auto it = units.cbegin(); it != units.cend(); ++it)
        parts << QStringLiteral("%1 %2").arg(QString::number(it.value(), 'g', 4), it.key());
    const QJsonObject total = quote.value("total").toObject();
    QString line = parts.join(", ");
    if (drafts && finals)
        line += tr(" · %1 draft, %2 final").arg(drafts).arg(finals);
    else if (drafts)
        line += tr(" · draft quality");
    const double pct = total.value("poolFraction").toDouble() * 100;
    if (pct > 0)
        line += tr(" · %1% of your monthly media")
                    .arg(pct < 10 ? QString::number(pct, 'f', 1) : QString::number(qRound(pct)));
    if (total.value("overageUsd").toDouble() > 0)
        line += tr(" · $%1 pay-as-you-go")
                    .arg(QString::number(total.value("overageUsd").toDouble(), 'f', 2));
    return line;
}

bool SpendGate::approve(const QString &actor,
                        const QString &summary,
                        const QJsonArray &requests,
                        QString *why)
{
    // 1. Quote.
    // The reply may arrive after a timeout: keep its state in shared storage, not on the stack.
    struct Wait
    {
        QJsonObject quote;
        QString error;
        bool done = false;
        QEventLoop loop;
    };
    auto wait = std::make_shared<Wait>();
    OneshotApi::instance().estimate(requests, [wait](const QJsonObject &q, const QString &e) {
        wait->quote = q;
        wait->error = e;
        wait->done = true;
        wait->loop.quit();
    });
    QTimer::singleShot(kQuoteTimeoutMs, &wait->loop, &QEventLoop::quit);
    if (!wait->done)
        wait->loop.exec();
    const QJsonObject quote = wait->quote;
    QString error = wait->done ? wait->error : tr("No answer from Oneshot Cloud for the price.");
    if (!error.isEmpty()) {
        if (why)
            *why = error;
        return false;
    }
    const QJsonObject total = quote.value("total").toObject();
    const QString detail = describe(quote);
    if (total.value("blocked").toBool()) {
        if (why)
            *why = tr("Your plan can't cover this right now (%1). Turn on pay-as-you-go, use the "
                      "relaxed queue, or generate less.")
                       .arg(detail);
        return false;
    }

    // 2. Small enough to go ahead on its own?
    const bool overage = total.value("overageUsd").toDouble() > 0;
    const bool yolo = ToolGateway::instance().mode() == Policy::Oneshot;
    const double limit = QSettings()
                             .value(yolo ? "oneshot/spendOneshotBudget" : "oneshot/spendAutoApprove",
                                    yolo ? 0.10 : 0.02)
                             .toDouble();
    if (!overage && total.value("poolFraction").toDouble() <= limit) {
        LOG_INFO() << "Spend auto-approved:" << summary << detail;
        return true;
    }

    // 3. Ask. One card at a time.
    if (m_wait) {
        if (why)
            *why = tr("Another spend is waiting for approval.");
        return false;
    }
    const int id = ++m_nextId;
    m_pending = QVariantMap{{"id", id},
                            {"actor", actor},
                            {"summary", summary},
                            {"detail", detail},
                            {"overage", overage}};
    m_answer = false;
    emit pendingChanged();
    QEventLoop loop;
    m_wait = &loop;
    QTimer::singleShot(kAnswerTimeoutMs, &loop, &QEventLoop::quit);
    loop.exec();
    m_wait = nullptr;
    const bool approved = m_answer;
    m_pending.clear();
    emit pendingChanged();
    LOG_INFO() << "Spend" << (approved ? "approved:" : "declined:") << summary << detail;
    if (!approved && why)
        *why = tr("The user declined this spend (%1). Suggest a cheaper way, e.g. keyframes or "
                  "drafts first.")
                   .arg(detail);
    return approved;
}

void SpendGate::respond(int id, bool approved)
{
    if (!m_wait || m_pending.value("id").toInt() != id)
        return;
    m_answer = approved;
    m_wait->quit();
}

} // namespace Oneshot
