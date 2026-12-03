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

#ifndef ONESHOT_ONESHOTAPI_H
#define ONESHOT_ONESHOTAPI_H

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

#include <functional>

class QNetworkReply;
class QTimer;

namespace Oneshot {

// Client for the Oneshot API (openapi/oneshot.v1.yaml in Sou-ly/oneshot-cloud).
// The app talks to model vendors only through this API, never directly.
//
// Server URL: ONESHOT_API_URL environment variable, else the "oneshot/apiUrl" setting,
// else http://localhost:8080/v1 (the local dev server, `npm run dev`). The app never
// knows whether it is talking to the local server, the spec mock, staging or production.
//
// Chat goes through Coproducer::OpenAiCompatibleProvider pointed at baseUrl() with
// token() as the bearer, because the API's chat endpoint is OpenAI-compatible.
class OneshotApi : public QObject
{
    Q_OBJECT

public:
    static OneshotApi &instance();

    QString baseUrl() const;
    void setBaseUrl(const QString &url);
    // ONESHOT_TOKEN environment variable, else the token saved by sign-in.
    QString token() const;
    bool isSignedIn() const { return !token().isEmpty(); }
    void signOut();

    // Device-code sign-in. Opens the approval page in the browser and polls until approved.
    void startSignIn();
    void cancelSignIn();

    // Submits POST /v1/generations and follows the job until it finishes.
    // `request` is a GenerationRequest; `saveDir` is where the result file goes.
    // Returns a local job key that later signals refer to.
    QString submitGeneration(const QJsonObject &request, const QString &saveDir);

    // POST /v1/generations/estimate: a quote for `requests` (nothing runs). Calls `done` with
    // the quote, or with an error message.
    void estimate(const QJsonArray &requests,
                  std::function<void(const QJsonObject &quote, const QString &error)> done);

    // Uploads a local file as a reference (POST /v1/uploads, then PUT to the signed URL).
    // Calls `done` with the upload id, or with an error message.
    void upload(const QString &path,
                std::function<void(const QString &uploadId, const QString &error)> done);

    // GET /v1/me/usage → usageUpdated(fraction of the 5-hour agent window used, 0..1).
    void fetchUsage();
    // GET /v1/catalog → agentModelChanged(default model of the oneshot/agent role).
    void fetchCatalog();

    // Account and subscription (oneshot-cloud docs/billing.md). Payment happens in the browser
    // on the provider's pages; the app only opens URLs and watches GET /me for the result.
    void fetchMe();                                        // → accountUpdated
    void fetchPlans();                                     // → plansUpdated
    void choosePlan(const QString &planId);                // checkout in the browser, or switch now
    void openBillingPortal();                              // card, invoices, cancel
    void setOverage(bool enabled, double monthlyLimitUsd); // pay-as-you-go → accountUpdated
    QJsonObject me() const { return m_me; }

signals:
    void signInCodeReady(const QString &userCode, const QString &verificationUrl);
    void signedIn(const QJsonObject &me);
    void signInFailed(const QString &message);
    // The server rejected the saved session (expired or signed out elsewhere).
    void signedOut(const QString &message);
    void generationProgress(const QString &key, const QString &status, double progress);
    void generationReady(const QString &key,
                         const QString &localPath,
                         const QJsonObject &generation);
    void generationFailed(const QString &key, const QString &message);
    void usageUpdated(double agentWindowUsed, const QJsonObject &usage);
    // The agent's model: id, display name, and the attribution its licence asks us to show.
    void agentModelChanged(const QString &modelId,
                           const QString &displayName,
                           const QString &attribution);
    void accountUpdated(const QJsonObject &me);
    void plansUpdated(const QString &provider, const QJsonArray &plans);
    // Something to tell the user about billing: "Finish checkout in your browser", errors, ...
    void billingNotice(const QString &message, bool isError);

private:
    explicit OneshotApi(QObject *parent = nullptr);
    QNetworkReply *send(const QByteArray &verb,
                        const QString &path,
                        const QJsonObject &body = {},
                        const QByteArray &idempotencyKey = {});
    static QString errorMessage(QNetworkReply *reply, const QByteArray &body);
    void pollSignIn();
    void pollGeneration(const QString &key, const QString &id, const QString &saveDir);
    void download(const QString &key, const QJsonObject &generation, const QString &saveDir);

    QNetworkAccessManager m_network;
    QTimer *m_signInTimer;
    QString m_deviceCode;
    int m_localKeys = 0;
    QJsonObject m_me;
    // After checkout opens: poll /me until the plan changes (or give up after 15 minutes).
    QTimer *m_planWatch;
    QString m_planBefore;
    int m_planWatchTicks = 0;
};

} // namespace Oneshot

#endif // ONESHOT_ONESHOTAPI_H
