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

#include "topbar.h"

#include "mainwindow.h"
#include "oneshot/cloud/environment.h"
#include "oneshot/cloud/oneshotapi.h"
#include "oneshot/gateway/toolgateway.h"

#include <QButtonGroup>
#include <QDateTime>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QStyle>
#include <QTimer>

namespace Oneshot {

TopBar::TopBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("OneshotTopBar");
    setAttribute(Qt::WA_StyledBackground);
    setFixedHeight(48);
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(14, 0, 14, 0);
    row->setSpacing(14);

    auto *logo = new QLabel(QStringLiteral("◆ Oneshot"), this);
    logo->setObjectName("Logo");
    m_file = new QLabel(this);
    m_file->setObjectName("File");
    row->addWidget(logo);
    // Non-prod builds say which server they use, so a staging app is never mistaken for the real one.
    if (!Environment::isProd()) {
        auto *env = new QLabel(Environment::name().toUpper(), this);
        env->setObjectName("Env");
        env->setToolTip(
            tr("Oneshot %1\nServer: %2").arg(Environment::version(), Environment::apiUrl()));
        row->addWidget(env, 0, Qt::AlignVCenter);
    }
    row->addWidget(m_file);
    row->addStretch(1);

    auto *modes = new QFrame(this);
    modes->setObjectName("Modes");
    auto *modeRow = new QHBoxLayout(modes);
    modeRow->setContentsMargins(3, 3, 3, 3);
    modeRow->setSpacing(2);
    auto *group = new QButtonGroup(this);
    const char *names[] = {QT_TR_NOOP("Ask"), QT_TR_NOOP("Review"), QT_TR_NOOP("Oneshot")};
    const char *tips[]
        = {QT_TR_NOOP("Read-only: the agent answers questions."),
           QT_TR_NOOP("Changes apply live and wait for you to accept or reject them."),
           QT_TR_NOOP("Changes apply and commit at once. Ctrl+Z still undoes a whole turn.")};
    for (int i = 0; i < 3; ++i) {
        m_modes[i] = new QPushButton(tr(names[i]), modes);
        m_modes[i]->setCheckable(true);
        m_modes[i]->setCursor(Qt::PointingHandCursor);
        m_modes[i]->setToolTip(tr(tips[i]));
        group->addButton(m_modes[i], i);
        modeRow->addWidget(m_modes[i]);
    }
    connect(group, &QButtonGroup::idClicked, this, [](int id) {
        ToolGateway::instance().setMode(Policy(id));
    });
    connect(&ToolGateway::instance(), &ToolGateway::modeChanged, this, &TopBar::syncMode);
    row->addWidget(modes);

    // The plan, as a chip: click for the account popup. Amber when the plan needs attention.
    m_plan = new QPushButton(this);
    m_plan->setObjectName("Plan");
    m_plan->setCursor(Qt::PointingHandCursor);
    m_plan->setVisible(false);
    connect(m_plan, &QPushButton::clicked, this, &TopBar::accountRequested);
    row->addWidget(m_plan);

    auto *meterLabel = new QLabel(tr("5h limit"), this);
    meterLabel->setObjectName("Meter");
    m_meter = new QProgressBar(this);
    m_meter->setRange(0, 100);
    m_meter->setTextVisible(false);
    m_meter->setFixedSize(90, 6);
    m_meterValue = new QLabel(QStringLiteral("—"), this);
    m_meterValue->setObjectName("Meter");
    m_meter->setToolTip(tr("Oneshot's use in the current 5-hour window of your plan."));
    row->addWidget(meterLabel);
    row->addWidget(m_meter);
    row->addWidget(m_meterValue);

    auto *exportButton = new QPushButton(tr("Export"), this);
    exportButton->setObjectName("Export");
    exportButton->setCursor(Qt::PointingHandCursor);
    connect(exportButton, &QPushButton::clicked, this, &TopBar::exportRequested);
    row->addWidget(exportButton);

    auto &api = OneshotApi::instance();
    connect(&api, &OneshotApi::usageUpdated, this, [this](double used) {
        m_meter->setValue(int(used * 100 + 0.5));
        m_meterValue->setText(QStringLiteral("%1%").arg(int(used * 100 + 0.5)));
    });
    connect(&api, &OneshotApi::signedIn, &api, &OneshotApi::fetchUsage);
    connect(&api, &OneshotApi::accountUpdated, this, [this](const QJsonObject &me) {
        const QJsonObject plan = me.value("plan").toObject();
        const QString status = plan.value("status").toString();
        const bool attention = status == QLatin1String("past_due");
        const QString end = QDateTime::fromString(plan.value("periodEnd").toString(), Qt::ISODate)
                                .toLocalTime()
                                .toString("MMM d");
        QString text = plan.value("name").toString();
        if (attention)
            text += tr(" · payment failed");
        else if (plan.value("cancelAtPeriodEnd").toBool() && !end.isEmpty())
            text += tr(" · ends %1").arg(end);
        m_plan->setText(text);
        m_plan->setProperty("attention", attention);
        m_plan->style()->unpolish(m_plan);
        m_plan->style()->polish(m_plan);
        m_plan->setToolTip(attention ? tr("Your last payment failed. Click to update your card.")
                                     : tr("Your plan and usage"));
        m_plan->setVisible(true);
    });
    connect(&api, &OneshotApi::signedOut, m_plan, &QWidget::hide);

    auto *refresh = new QTimer(this);
    refresh->setInterval(60000);
    connect(refresh, &QTimer::timeout, &api, &OneshotApi::fetchUsage);
    connect(refresh, &QTimer::timeout, &api, &OneshotApi::fetchMe);
    refresh->start();
    QTimer::singleShot(1500, &api, &OneshotApi::fetchUsage);
    QTimer::singleShot(1500, &api, &OneshotApi::fetchMe);

    // Poll the project file name; MainWindow has no signal for it.
    auto *fileTimer = new QTimer(this);
    fileTimer->setInterval(1000);
    connect(fileTimer, &QTimer::timeout, this, &TopBar::updateFile);
    fileTimer->start();
    updateFile();
    syncMode();
}

void TopBar::syncMode()
{
    const int m = int(ToolGateway::instance().mode());
    for (int i = 0; i < 3; ++i)
        m_modes[i]->setChecked(i == m);
}

void TopBar::updateFile()
{
    const QString f = MAIN.fileName();
    m_file->setText(f.isEmpty() ? tr("Untitled project") : QFileInfo(f).fileName());
}

} // namespace Oneshot
