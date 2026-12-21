#pragma once

#include <QByteArray>
#include <QCache>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTemporaryFile>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

#include <functional>
#include <memory>
#include <optional>

struct PublicationItem
{
    QString id;
    QString title;
    QString content;
    QString type;
    qint64 version;
    QUuid resourceId;
    QString publishedAt;
    bool targeted = false;
    QString liveTicket;
    bool alarm = false;
};

class PublicationApi final : public QObject
{
    Q_OBJECT

public:
    explicit PublicationApi(const QUrl &server, QObject *parent = nullptr);

    static bool isValidServerUrl(const QUrl &url, QString *errorMessage = nullptr);
    static QString deriveTerminalId(const QString &terminalName);
    QUrl server() const;
    void setServer(const QUrl &server);
    void setTerminal(const QString &terminalId, const QString &terminalName);
    QString terminalId() const;
    QString terminalName() const;

    void requestCaptcha();
    void signIn(const QString &username, const QString &password, const QString &answer);
    void signOut();
    void setSessionToken(const QByteArray &token);
    bool sendHeartbeat(const QString &currentTitle);
    void fetchPublications();
    void fetchImage(const QUuid &resourceId);
    void cancelImage();
    void fetchVideo(const QUuid &resourceId);
    void cancelVideo();

signals:
    void captchaReady(bool enabled, const QByteArray &image);
    void captchaFailed(const QString &message);
    void signedIn();
    void signInFailed(const QString &message);
    void publicationsReady(const QList<PublicationItem> &publications);
    void imageReady(const QUuid &resourceId, const QImage &image);
    void imageFailed(const QUuid &resourceId, const QString &message);
    void videoProgress(const QUuid &resourceId, qint64 received, qint64 total);
    void videoReady(const QUuid &resourceId, const std::shared_ptr<QTemporaryFile> &file);
    void videoFailed(const QUuid &resourceId, const QString &message);
    void syncFailed(const QString &message);
    void sessionEnded(const QString &message);

private:
    struct Response
    {
        QJsonObject json;
        QString error;
        int code = 0;
    };

    void send(const QString &path, const std::optional<QJsonObject> &body,
              std::function<void(const Response &)> onFinished,
              const QUrlQuery &query = {});
    void readPublications(const Response &response);
    void removeUnpublishedMedia(const QSet<QUuid> &publishedAssets);
    QNetworkRequest makeRequest(const QString &path, const QByteArray &accept,
                                const QUrlQuery &query = {}) const;
    QUrlQuery terminalQuery() const;

    QUrl m_server;
    QNetworkAccessManager m_network;
    QString m_terminalId;
    QString m_terminalName;
    QString m_captchaUuid;
    QByteArray m_token;
    QNetworkReply *m_imageReply = nullptr;
    QNetworkReply *m_videoReply = nullptr;
    QNetworkReply *m_heartbeatReply = nullptr;
    QCache<QUuid, QImage> m_images{128 * 1024 * 1024};
    QCache<QUuid, std::shared_ptr<QTemporaryFile>> m_videos{256 * 1024 * 1024};
};
