#pragma once

#include <QByteArray>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QTemporaryFile>
#include <QUrl>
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
};

class PublicationApi final : public QObject
{
    Q_OBJECT

public:
    explicit PublicationApi(const QUrl &server, QObject *parent = nullptr);

    void requestCaptcha();
    void signIn(const QString &username, const QString &password, const QString &answer);
    void setSessionToken(const QByteArray &token);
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
              std::function<void(const Response &)> onFinished);
    void readPublications(const Response &response);
    QNetworkRequest makeRequest(const QString &path, const QByteArray &accept) const;

    QUrl m_server;
    QNetworkAccessManager m_network;
    QString m_captchaUuid;
    QByteArray m_token;
    QNetworkReply *m_imageReply = nullptr;
    QNetworkReply *m_videoReply = nullptr;
};
