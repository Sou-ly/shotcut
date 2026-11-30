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

#include "oneshotapi.h"

#include "Logger.h"

#include <QDesktopServices>
#include <QDir>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QSettings>
#include <QSysInfo>
#include <QTimer>
#include <QUrl>
#include <QUuid>

namespace Oneshot {

namespace {
const char *kDefaultUrl = "http://localhost:8080/v1";
const char *kUrlKey = "oneshot/apiUrl";
// Prototype: the token sits in QSettings. Before release it moves to the OS keychain.
const char *kTokenKey = "oneshot/token";

bool isTerminal(const QString &status)
{
    return status == "succeeded" || status == "failed" || status == "canceled";
}
} // namespace

OneshotApi &OneshotApi::instance()
{
    static OneshotApi api;
    return api;
}

OneshotApi::OneshotApi(QObject *parent)
    : QObject(parent)
    , m_signInTimer(new QTimer(this))
{
    m_signInTimer->setSingleShot(true);
    connect(m_signInTimer, &QTimer::timeout, this, &OneshotApi::pollSignIn);
}

QString OneshotApi::baseUrl() const
{
    QString url = qEnvironmentVariable("ONESHOT_API_URL");
    if (url.isEmpty())
        url = QSettings().value(kUrlKey, QString::fromLatin1(kDefaultUrl)).toString();
    while (url.endsWith('/'))
        url.chop(1);
    return url;
}

void OneshotApi::setBaseUrl(const QString &url)
{
    QSettings().setValue(kUrlKey, url);
}

QString OneshotApi::token() const
{
    // ONESHOT_TOKEN (e.g. "dev:me:studio" against the local server) skips sign-in for
    // scripted tests and CI. See docs/dev-mode.md in oneshot-cloud.
    const QString env = qEnvironmentVariable("ONESHOT_TOKEN");
    return env.isEmpty() ? QSettings().value(kTokenKey).toString() : env;
}

void OneshotApi::signOut()
{
    QSettings().remove(kTokenKey);
}

QNetworkReply *OneshotApi::send(const QByteArray &verb,
                                const QString &path,
                                const QJsonObject &body,
                                const QByteArray &idempotencyKey)
{
    QNetworkRequest request(QUrl(path.startsWith("http") ? path : baseUrl() + path));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("X-Request-Id", QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8());
    if (isSignedIn())
        request.setRawHeader("Authorization", "Bearer " + token().toUtf8());
    if (!idempotencyKey.isEmpty())
        request.setRawHeader("Idempotency-Key", idempotencyKey);
    const QByteArray payload = body.isEmpty() && verb == "GET" ? QByteArray()
                                                               : QJsonDocument(body).toJson(QJsonDocument::Compact);
    return m_network.sendCustomRequest(request, verb, payload);
}

QString OneshotApi::errorMessage(QNetworkReply *reply, const QByteArray &body)
{
    // Error shape: {"error": {"type", "code", "message", ...}} (docs/api-conventions.md).
    const QJsonObject e = QJsonDocument::fromJson(body).object().value("error").toObject();
    if (!e.isEmpty())
        return e.value("message").toString();
    if (reply->error() == QNetworkReply::ConnectionRefusedError)
        return tr("Can't reach the Oneshot server at %1. For local development run `npm run dev` in oneshot-cloud.")
            .arg(OneshotApi::instance().baseUrl());
    return reply->errorString();
}

// ------------------------------------------------------------------ sign-in

void OneshotApi::startSignIn()
{
    cancelSignIn();
    auto *reply = send("POST",
                       "/auth/device-codes",
                       QJsonObject{{"deviceName", QSysInfo::machineHostName().left(80)},
                                   {"clientVersion", QStringLiteral("oneshot-prototype")}});
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            emit signInFailed(errorMessage(reply, body));
            return;
        }
        const QJsonObject o = QJsonDocument::fromJson(body).object();
        m_deviceCode = o.value("deviceCode").toString();
        const QString url = o.value("verificationUrl").toString();
        emit signInCodeReady(o.value("userCode").toString(), url);
        QDesktopServices::openUrl(QUrl(url));
        m_signInTimer->start(qMax(1, o.value("pollIntervalSec").toInt(5)) * 1000);
    });
}

void OneshotApi::cancelSignIn()
{
    m_signInTimer->stop();
    m_deviceCode.clear();
}

void OneshotApi::pollSignIn()
{
    if (m_deviceCode.isEmpty())
        return;
    auto *reply = send("POST", QStringLiteral("/auth/device-codes/%1/token").arg(m_deviceCode));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 428) { // authorization_pending
            m_signInTimer->start(3000);
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            m_deviceCode.clear();
            emit signInFailed(errorMessage(reply, body));
            return;
        }
        m_deviceCode.clear();
        const QJsonObject o = QJsonDocument::fromJson(body).object();
        const QJsonObject session = o.value("session").toObject();
        // One exchanger per session kind (docs/dev-mode.md). The prototype supports "bearer";
        // "firebase_custom_token" needs the Firebase exchange, which comes with production sign-in.
        if (session.value("kind").toString() != QLatin1String("bearer")) {
            emit signInFailed(tr("This server uses \"%1\" sign-in, which this prototype doesn't support yet.")
                                  .arg(session.value("kind").toString()));
            return;
        }
        QSettings().setValue(kTokenKey, session.value("token").toString());
        emit signedIn(o.value("user").toObject());
    });
}

// ------------------------------------------------------------------ quotes and uploads

void OneshotApi::estimate(const QJsonArray &requests,
                          std::function<void(const QJsonObject &, const QString &)> done)
{
    auto *reply = send("POST", "/generations/estimate", QJsonObject{{"requests", requests}});
    connect(reply, &QNetworkReply::finished, this, [reply, done]() {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError)
            done({}, errorMessage(reply, body));
        else
            done(QJsonDocument::fromJson(body).object(), QString());
    });
}

void OneshotApi::upload(const QString &path, std::function<void(const QString &, const QString &)> done)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        done({}, tr("Can't read %1").arg(path));
        return;
    }
    const QByteArray data = file.readAll();
    const QString suffix = QFileInfo(path).suffix().toLower();
    const QString type = suffix == "png"                     ? "image/png"
                         : (suffix == "jpg" || suffix == "jpeg") ? "image/jpeg"
                         : suffix == "webp"                  ? "image/webp"
                         : suffix == "wav"                   ? "audio/wav"
                         : suffix == "mp3"                   ? "audio/mpeg"
                         : suffix == "mp4"                   ? "video/mp4"
                                                             : QString();
    if (type.isEmpty()) {
        done({}, tr("%1 files can't be used as references (use png, jpg, webp, wav, mp3 or mp4).").arg(suffix));
        return;
    }
    const QJsonObject meta{{"contentType", type},
                           {"bytes", qint64(data.size())},
                           {"sha256", QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex())},
                           {"filename", QFileInfo(path).fileName().left(200)}};
    auto *reply = send("POST", "/uploads", meta, QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, data, done]() {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            done({}, errorMessage(reply, body));
            return;
        }
        const QJsonObject up = QJsonDocument::fromJson(body).object();
        QNetworkRequest put{QUrl(up.value("putUrl").toString())};
        const QJsonObject headers = up.value("putHeaders").toObject();
        for (auto it = headers.begin(); it != headers.end(); ++it)
            put.setRawHeader(it.key().toUtf8(), it.value().toString().toUtf8());
        auto *putReply = m_network.put(put, data);
        const QString id = up.value("id").toString();
        connect(putReply, &QNetworkReply::finished, this, [putReply, id, done]() {
            putReply->deleteLater();
            if (putReply->error() != QNetworkReply::NoError)
                done({}, putReply->errorString());
            else
                done(id, QString());
        });
    });
}

// ------------------------------------------------------------------ account

void OneshotApi::fetchUsage()
{
    if (!isSignedIn())
        return;
    auto *reply = send("GET", "/me/usage");
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError)
            return;
        const QJsonObject u = QJsonDocument::fromJson(reply->readAll()).object();
        double used = 0;
        for (const auto &w : u.value("windows").toArray()) {
            if (w.toObject().value("id").toString() == QLatin1String("agent.5h"))
                used = w.toObject().value("used").toDouble();
        }
        emit usageUpdated(used, u);
    });
}

void OneshotApi::fetchCatalog()
{
    if (!isSignedIn())
        return;
    auto *reply = send("GET", "/catalog");
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError)
            return;
        const QJsonObject c = QJsonDocument::fromJson(reply->readAll()).object();
        for (const auto &r : c.value("roles").toArray()) {
            if (r.toObject().value("id").toString() == QLatin1String("oneshot/agent"))
                emit agentModelChanged(r.toObject().value("defaultModel").toString());
        }
    });
}

// ------------------------------------------------------------------ generations

QString OneshotApi::submitGeneration(const QJsonObject &request, const QString &saveDir)
{
    const QString key = QStringLiteral("job%1").arg(++m_localKeys);
    auto *reply = send("POST", "/generations", request, QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, saveDir]() {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            emit generationFailed(key, errorMessage(reply, body));
            return;
        }
        const QJsonObject g = QJsonDocument::fromJson(body).object();
        emit generationProgress(key, g.value("status").toString(), 0);
        if (g.value("status").toString() == QLatin1String("succeeded"))
            download(key, g, saveDir);
        else
            pollGeneration(key, g.value("id").toString(), saveDir);
    });
    return key;
}

// Polling is equivalent to the SSE stream (api-conventions.md) and simpler for a prototype.
void OneshotApi::pollGeneration(const QString &key, const QString &id, const QString &saveDir)
{
    QTimer::singleShot(1000, this, [this, key, id, saveDir]() {
        auto *reply = send("GET", "/generations/" + id);
        connect(reply, &QNetworkReply::finished, this, [this, reply, key, id, saveDir]() {
            reply->deleteLater();
            const QByteArray body = reply->readAll();
            if (reply->error() != QNetworkReply::NoError) {
                emit generationFailed(key, errorMessage(reply, body));
                return;
            }
            const QJsonObject g = QJsonDocument::fromJson(body).object();
            const QString status = g.value("status").toString();
            emit generationProgress(key, status, g.value("progress").toDouble());
            if (status == QLatin1String("succeeded"))
                download(key, g, saveDir);
            else if (isTerminal(status))
                emit generationFailed(key, g.value("error").toObject().value("message").toString(status));
            else
                pollGeneration(key, id, saveDir);
        });
    });
}

void OneshotApi::download(const QString &key, const QJsonObject &generation, const QString &saveDir)
{
    const QJsonObject file = generation.value("result").toObject().value("files").toArray().at(0).toObject();
    const QString url = file.value("url").toString();
    if (url.isEmpty()) {
        emit generationFailed(key, tr("The generation has no file."));
        return;
    }
    // Signed URLs carry their own auth; don't send our bearer token to storage hosts.
    QNetworkRequest request{QUrl(url)};
    auto *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, generation, file, saveDir]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit generationFailed(key, reply->errorString());
            return;
        }
        const QString type = file.value("contentType").toString();
        const QString ext = type.contains("png")    ? "png"
                            : type.contains("jpeg") ? "jpg"
                            : type.contains("mp4")  ? "mp4"
                            : type.contains("mpeg") ? "mp3"
                            : type.contains("wav")  ? "wav"
                                                    : "bin";
        QDir().mkpath(saveDir);
        const QString kind = generation.value("kind").toString();
        const QString path = QDir(saveDir).absoluteFilePath(
            QStringLiteral("%1_%2.%3").arg(kind, generation.value("id").toString(), ext));
        QFile out(path);
        if (!out.open(QIODevice::WriteOnly)) {
            emit generationFailed(key, tr("Can't write %1").arg(path));
            return;
        }
        out.write(reply->readAll());
        out.close();
        // Provenance sidecar next to the file (blueprint: "Where references and generated media live").
        QFile sidecar(path + ".gen.json");
        if (sidecar.open(QIODevice::WriteOnly))
            sidecar.write(QJsonDocument(generation).toJson());
        emit generationReady(key, path, generation);
    });
}

} // namespace Oneshot
