#include "publication_api.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>

#include <memory>

Q_LOGGING_CATEGORY(mediaCacheLog, "multimedia.cache", QtWarningMsg)

PublicationApi::PublicationApi(const QUrl &server, QObject *parent)
    : QObject(parent), m_server(server)
{
}

bool PublicationApi::isValidServerUrl(const QUrl &url, QString *errorMessage)
{
    const QString host = url.host();
    const bool loopbackHttp = url.scheme() == QStringLiteral("http")
        && (host == QStringLiteral("127.0.0.1") || host == QStringLiteral("::1")
            || host == QStringLiteral("localhost"));
    if (!url.isValid() || host.isEmpty() || !url.userInfo().isEmpty()
        || url.hasQuery() || url.hasFragment()
        || (!loopbackHttp && url.scheme() != QStringLiteral("https"))) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("服务端地址仅支持本机 http://127.0.0.1 或 https:// 地址");
        }
        return false;
    }
    return true;
}

QUrl PublicationApi::server() const
{
    return m_server;
}

QString PublicationApi::deriveTerminalId(const QString &terminalName)
{
    const QByteArray digest = QCryptographicHash::hash(
        terminalName.trimmed().toUtf8(), QCryptographicHash::Sha256).toHex();
    return QStringLiteral("term-") + QString::fromLatin1(digest.left(12));
}

void PublicationApi::setTerminal(const QString &terminalId, const QString &terminalName)
{
    const QString cleanName = terminalName.trimmed();
    const QString cleanId = terminalId.trimmed().isEmpty() && !cleanName.isEmpty()
        ? deriveTerminalId(cleanName)
        : terminalId.trimmed();
    if (cleanId != m_terminalId) {
        cancelImage();
        cancelVideo();
        m_images.clear();
        m_videos.clear();
    }
    m_terminalId = cleanId;
    m_terminalName = cleanName;
}

QString PublicationApi::terminalId() const
{
    return m_terminalId;
}

QString PublicationApi::terminalName() const
{
    return m_terminalName;
}

void PublicationApi::setServer(const QUrl &server)
{
    QUrl normalized = server;
    QString basePath = normalized.path();
    while (basePath.endsWith(u'/')) {
        basePath.chop(1);
    }
    normalized.setPath(basePath);
    if (normalized == m_server) {
        return;
    }
    cancelImage();
    cancelVideo();
    if (m_heartbeatReply) {
        auto *hb = m_heartbeatReply;
        m_heartbeatReply = nullptr;
        hb->abort();
    }
    m_captchaUuid.clear();
    m_token.clear();
    m_images.clear();
    m_videos.clear();
    m_server = normalized;
}

void PublicationApi::signOut()
{
    if (!m_token.isEmpty()) {
        if (!m_terminalId.isEmpty()) {
            const QJsonObject payload{{QStringLiteral("terminalId"), m_terminalId}};
            auto offlineReq = makeRequest(QStringLiteral("/api/display/offline"), "application/json");
            offlineReq.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
            QNetworkReply *offlineReply = m_network.post(
                offlineReq, QJsonDocument(payload).toJson(QJsonDocument::Compact));
            QTimer::singleShot(2500, offlineReply, [offlineReply] { offlineReply->abort(); });
            connect(offlineReply, &QNetworkReply::finished, offlineReply, &QObject::deleteLater);
        }
        auto request = makeRequest(QStringLiteral("/logout"), "application/json");
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        QNetworkReply *reply = m_network.post(request, QByteArray());
        QTimer::singleShot(3000, reply, [reply] { reply->abort(); });
        connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    }
    cancelImage();
    cancelVideo();
    if (m_heartbeatReply) {
        auto *hb = m_heartbeatReply;
        m_heartbeatReply = nullptr;
        hb->abort();
    }
    m_captchaUuid.clear();
    m_token.clear();
    m_images.clear();
    m_videos.clear();
}

bool PublicationApi::sendHeartbeat(const QString &currentTitle)
{
    if (m_token.isEmpty() || m_terminalId.isEmpty() || m_terminalName.isEmpty() || m_heartbeatReply) {
        return false;
    }
    const QJsonObject payload{
        {QStringLiteral("terminalId"), m_terminalId},
        {QStringLiteral("terminalName"), m_terminalName},
        {QStringLiteral("currentTitle"), currentTitle.left(120)}
    };
    auto request = makeRequest(QStringLiteral("/api/display/heartbeat"), "application/json");
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setTransferTimeout(4000);
    QNetworkReply *reply = m_network.post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    m_heartbeatReply = reply;
    QTimer::singleShot(4500, reply, [reply] { reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply == m_heartbeatReply) {
            m_heartbeatReply = nullptr;
        }
    });
    return true;
}

void PublicationApi::requestCaptcha()
{
    m_captchaUuid.clear();
    send(QStringLiteral("/captchaImage"), std::nullopt, [this](const Response &response) {
        if (!response.error.isEmpty()) {
            emit captchaFailed(response.error);
            return;
        }

        const bool enabled = response.json.value(QStringLiteral("captchaEnabled")).toBool(true);
        const auto image = QByteArray::fromBase64(response.json.value(QStringLiteral("img")).toString().toLatin1());
        m_captchaUuid = response.json.value(QStringLiteral("uuid")).toString();
        if (enabled && (m_captchaUuid.isEmpty() || image.isEmpty())) {
            emit captchaFailed(QStringLiteral("服务端返回的验证码无效"));
            return;
        }
        emit captchaReady(enabled, image);
    });
}

void PublicationApi::signIn(const QString &username, const QString &password, const QString &answer)
{
    const QJsonObject credentials{
        {QStringLiteral("username"), username},
        {QStringLiteral("password"), password},
        {QStringLiteral("code"), answer},
        {QStringLiteral("uuid"), m_captchaUuid}
    };
    send(QStringLiteral("/login"), credentials, [this](const Response &response) {
        if (!response.error.isEmpty()) {
            emit signInFailed(response.error);
            return;
        }

        m_token = response.json.value(QStringLiteral("token")).toString().toLatin1();
        if (m_token.isEmpty()) {
            emit signInFailed(QStringLiteral("服务端未返回登录令牌"));
            return;
        }
        emit signedIn();
    });
}

void PublicationApi::setSessionToken(const QByteArray &token)
{
    m_token = token;
}

void PublicationApi::fetchPublications()
{
    auto query = terminalQuery();
    query.addQueryItem(QStringLiteral("includeLive"), QStringLiteral("true"));
    send(QStringLiteral("/api/display/publications"), std::nullopt,
         [this, token = m_token, terminal = m_terminalId](const Response &response) {
             if (token == m_token && terminal == m_terminalId) {
                 readPublications(response);
             }
         }, query);
}

QUrlQuery PublicationApi::terminalQuery() const
{
    QUrlQuery query;
    if (!m_terminalId.isEmpty()) {
        query.addQueryItem(QStringLiteral("terminalId"), m_terminalId);
    }
    return query;
}

QNetworkRequest PublicationApi::makeRequest(const QString &path, const QByteArray &accept,
                                            const QUrlQuery &query) const
{
    QUrl url = m_server;
    QString basePath = url.path();
    while (basePath.endsWith(u'/')) {
        basePath.chop(1);
    }
    url.setPath(basePath + path);
    if (!query.isEmpty()) {
        url.setQuery(query);
    }
    QNetworkRequest request(url);
    request.setRawHeader("Accept", accept);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(8000);
    if (!m_token.isEmpty()) {
        request.setRawHeader("Authorization", "Bearer " + m_token);
    }
    return request;
}

void PublicationApi::send(const QString &path, const std::optional<QJsonObject> &body,
                          std::function<void(const Response &)> onFinished,
                          const QUrlQuery &query)
{
    auto request = makeRequest(path, "application/json", query);

    QNetworkReply *reply = nullptr;
    if (body) {
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        reply = m_network.post(request, QJsonDocument(*body).toJson(QJsonDocument::Compact));
    } else {
        reply = m_network.get(request);
    }

    QTimer::singleShot(10000, reply, [reply] { reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [reply, onFinished = std::move(onFinished)] {
        reply->deleteLater();
        Response response;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || status != 200) {
            response.code = status;
            response.error = status ? QStringLiteral("HTTP %1").arg(status) : reply->errorString();
        } else {
            response.json = QJsonDocument::fromJson(reply->readAll()).object();
            response.code = response.json.value(QStringLiteral("code")).toInt();
            if (response.code != 200) {
                response.error = response.json.value(QStringLiteral("msg")).toString(
                    QStringLiteral("服务端响应格式无效"));
            }
        }
        onFinished(response);
    });
}

void PublicationApi::readPublications(const Response &response)
{
    if (response.code == 401 || response.code == 403) {
        m_token.clear();
        cancelImage();
        cancelVideo();
        m_images.clear();
        m_videos.clear();
        emit sessionEnded(response.code == 401 ? QStringLiteral("会话已失效，请重新登录")
                                               : QStringLiteral("当前账号没有展示权限"));
        return;
    }
    if (!response.error.isEmpty()) {
        emit syncFailed(response.error);
        return;
    }

    const auto data = response.json.value(QStringLiteral("data"));
    if (!data.isArray()) {
        emit syncFailed(QStringLiteral("发布列表格式无效"));
        return;
    }

    static const QRegularExpression ticketPattern(QStringLiteral("^[0-9a-f]{32}$"));
    QList<PublicationItem> publications;
    QSet<QString> ids;
    QSet<QUuid> publishedAssets;
    for (const auto &item : data.toArray()) {
        const auto row = item.toObject();
        const auto id = row.value(QStringLiteral("id")).toString();
        const auto title = row.value(QStringLiteral("title")).toString();
        const auto content = row.value(QStringLiteral("content"));
        const auto version = row.value(QStringLiteral("version")).toInteger(-1);
        const auto type = row.value(QStringLiteral("type")).toString();
        const QUuid resourceId(row.value(QStringLiteral("resourceId")).toString());
        const QString ticket = row.value(QStringLiteral("liveTicket")).toString();
        const auto alarm = row.value(QStringLiteral("alarm"));
        const bool validLive = type == QStringLiteral("live") && resourceId.isNull()
            && ticketPattern.match(ticket).hasMatch();
        const bool validText = type == QStringLiteral("text") && !content.toString().isEmpty() && resourceId.isNull();
        const bool validMedia = (type == QStringLiteral("image") || type == QStringLiteral("video"))
            && !resourceId.isNull();
        if (id.isEmpty() || ids.contains(id) || title.isEmpty() || !content.isString()
            || (!alarm.isUndefined() && !alarm.isBool()) || (alarm.toBool() && !validLive)
            || version < 1 || (!validText && !validMedia && !validLive)) {
            emit syncFailed(QStringLiteral("发布列表包含无效通知"));
            return;
        }
        ids.insert(id);
        if (validMedia) {
            publishedAssets.insert(resourceId);
        }
        const auto publishedAt = row.value(QStringLiteral("publishedAt")).toString();
        const bool targeted = !row.value(QStringLiteral("targetTerminalId")).toString().isEmpty();
        publications.append({ id, title, content.toString(), type, version, resourceId, publishedAt, targeted, ticket, alarm.toBool() });
    }
    removeUnpublishedMedia(publishedAssets);
    emit publicationsReady(publications);
}

void PublicationApi::removeUnpublishedMedia(const QSet<QUuid> &publishedAssets)
{
    const auto prune = [&publishedAssets](auto &cache) {
        for (const auto &id : cache.keys()) {
            if (!publishedAssets.contains(id)) {
                cache.remove(id);
            }
        }
    };
    prune(m_images);
    prune(m_videos);
}

void PublicationApi::fetchImage(const QUuid &resourceId)
{
    constexpr qint64 maxImageBytes = 8 * 1024 * 1024;
    cancelImage();
    const QString id = resourceId.toString(QUuid::WithoutBraces);
    if (const auto *cached = m_images.object(resourceId)) {
        const QImage image = *cached;
        qCDebug(mediaCacheLog).noquote() << "image cache hit" << id;
        emit imageReady(resourceId, image);
        return;
    }

    const QString path = QStringLiteral("/api/display/assets/") + id;
    qCDebug(mediaCacheLog).noquote() << "image download" << id;
    QNetworkReply *reply = m_network.get(makeRequest(path, "image/png, image/jpeg", terminalQuery()));
    m_imageReply = reply;
    reply->setReadBufferSize(128 * 1024);
    QTimer::singleShot(10000, reply, [reply] { reply->abort(); });

    const auto payload = std::make_shared<QByteArray>();
    connect(reply, &QNetworkReply::readyRead, this, [reply, payload] {
        payload->append(reply->read(maxImageBytes + 1 - payload->size()));
        if (payload->size() > maxImageBytes) {
            reply->abort();
        }
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, resourceId, payload] {
        reply->deleteLater();
        if (reply != m_imageReply) {
            return;
        }
        m_imageReply = nullptr;
        if (payload->size() <= maxImageBytes && reply->bytesAvailable() > 0) {
            payload->append(reply->read(maxImageBytes + 1 - payload->size()));
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 401 || status == 403) {
            m_token.clear();
            cancelVideo();
            m_images.clear();
            m_videos.clear();
            emit sessionEnded(status == 401 ? QStringLiteral("会话已失效，请重新登录")
                                            : QStringLiteral("当前账号没有展示权限"));
            return;
        }
        const auto length = reply->header(QNetworkRequest::ContentLengthHeader);
        if (reply->error() != QNetworkReply::NoError || status != 200 || payload->size() > maxImageBytes
            || (length.isValid() && length.toLongLong() != payload->size())) {
            emit imageFailed(resourceId, QStringLiteral("图片下载失败"));
            return;
        }

        const auto contentType = reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
        if (contentType != "image/png" && contentType != "image/jpeg") {
            emit imageFailed(resourceId, QStringLiteral("服务端响应的图片格式无效"));
            return;
        }
        QBuffer bytes(payload.get());
        bytes.open(QIODevice::ReadOnly);
        QImageReader reader(&bytes, contentType.mid(6));
        reader.setAutoTransform(true);
        const QImage image = reader.read();
        if (image.isNull()) {
            emit imageFailed(resourceId, QStringLiteral("图片解码失败"));
            return;
        }
        m_images.insert(resourceId, new QImage(image), image.sizeInBytes());
        emit imageReady(resourceId, image);
    });
}

void PublicationApi::cancelImage()
{
    if (m_imageReply) {
        auto *reply = m_imageReply;
        m_imageReply = nullptr;
        reply->abort();
    }
}

void PublicationApi::fetchVideo(const QUuid &resourceId)
{
    constexpr qint64 maxVideoBytes = 100 * 1024 * 1024;
    cancelVideo();
    const QString id = resourceId.toString(QUuid::WithoutBraces);
    if (const auto *cached = m_videos.object(resourceId)) {
        const auto file = *cached;
        if (QFile::exists(file->fileName())) {
            qCDebug(mediaCacheLog).noquote() << "video cache hit" << id;
            emit videoReady(resourceId, file);
            return;
        }
        m_videos.remove(resourceId);
    }

    const auto file = std::make_shared<QTemporaryFile>(
        QDir(QDir::tempPath()).filePath(QStringLiteral("multimedia-display-XXXXXX.mp4")));
    if (!file->open()) {
        emit videoFailed(resourceId, QStringLiteral("无法创建视频临时文件"));
        return;
    }

    const QString path = QStringLiteral("/api/display/assets/") + id;
    auto request = makeRequest(path, "video/mp4", terminalQuery());
    request.setTransferTimeout(15000);
    qCDebug(mediaCacheLog).noquote() << "video download" << id;
    auto *reply = m_network.get(request);
    m_videoReply = reply;
    reply->setReadBufferSize(256 * 1024);
    QTimer::singleShot(120000, reply, [reply] { reply->abort(); });

    const auto writeAvailable = [reply, file] {
        const auto bytes = reply->readAll();
        return file->pos() + bytes.size() <= maxVideoBytes && file->write(bytes) == bytes.size();
    };
    connect(reply, &QNetworkReply::readyRead, this, [reply, writeAvailable] {
        if (!writeAvailable()) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this, reply, resourceId](qint64 received, qint64 total) {
        if (reply == m_videoReply) {
            emit videoProgress(resourceId, received, total);
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, resourceId, file, writeAvailable] {
        reply->deleteLater();
        if (reply != m_videoReply) {
            return;
        }
        m_videoReply = nullptr;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 401 || status == 403) {
            m_token.clear();
            cancelImage();
            m_images.clear();
            m_videos.clear();
            emit sessionEnded(status == 401 ? QStringLiteral("会话已失效，请重新登录")
                                            : QStringLiteral("当前账号没有展示权限"));
            return;
        }
        const auto contentType = reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
        const qint64 expectedBytes = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
        if (reply->error() != QNetworkReply::NoError || status != 200 || contentType != "video/mp4"
            || !writeAvailable() || expectedBytes < 1 || expectedBytes != file->pos() || !file->flush()) {
            emit videoFailed(resourceId, QStringLiteral("视频下载失败，请检查连接后立即同步重试"));
            return;
        }
        file->close();
        m_videos.insert(resourceId, new std::shared_ptr<QTemporaryFile>(file), expectedBytes);
        emit videoReady(resourceId, file);
    });
}

void PublicationApi::cancelVideo()
{
    if (m_videoReply) {
        auto *reply = m_videoReply;
        m_videoReply = nullptr;
        reply->abort();
    }
}
