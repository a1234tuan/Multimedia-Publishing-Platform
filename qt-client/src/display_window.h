#pragma once

#include <QHash>
#include <QTimer>
#include <QWidget>

#include "publication_api.h"

class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class VideoPanel;

class DisplayWindow final : public QWidget
{
    Q_OBJECT

public:
    explicit DisplayWindow(const QByteArray &sessionToken = {},
                           const QString &serverOverride = {},
                           const QString &terminalNameOverride = {},
                           const QString &terminalIdOverride = {},
                           QWidget *parent = nullptr);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    enum class ConnectionState {
        Syncing,
        Online,
        Offline
    };

    void applyStyleSheet();
    QWidget *createLoginPage();
    QWidget *createDisplayPage();
    bool applyServerInput();
    bool applyTerminalInput();
    void loadCaptcha();
    void submitLogin();
    void signOutToLogin();
    void showLogin(const QString &message);
    void startDisplay();
    void sendHeartbeatNow();
    QString currentDisplayedTitle() const;
    void refresh(bool manual = false);
    void showPublications(const QList<PublicationItem> &publications);
    void finishRefresh();
    void showSelected(int row);
    void loadSelectedImage();
    void clearImage();
    void renderImage();
    void loadSelectedVideo();
    void syncSelectedLive();
    void clearVideo();
    void setConnectionState(ConnectionState state);
    void setFullscreenMode(bool enabled);

    PublicationApi m_api;
    QTimer m_timer;
    QTimer m_heartbeatTimer;
    QTimer m_liveLease;
    QString m_explicitTerminalId;
    QString m_reportedTitle;
    QString m_lastMediaId;
    QList<PublicationItem> m_publications;
    QUuid m_imageId;
    QImage m_image;
    bool m_imageLoading = false;
    bool m_imageFailed = false;
    QUuid m_videoId;
    QHash<QUuid, qint64> m_videoPositions;
    bool m_videoRequested = false;
    bool m_videoFailed = false;
    bool m_fetching = false;
    bool m_hasSnapshot = false;
    bool m_disconnected = false;
    bool m_fullscreen = false;
    int m_consecutiveFailures = 0;

    QStackedWidget *m_pages;
    QLineEdit *m_serverInput;
    QLineEdit *m_terminalInput;
    QLineEdit *m_username;
    QLineEdit *m_password;
    QLineEdit *m_answer;
    QLabel *m_captchaImage;
    QLabel *m_loginStatus;
    QPushButton *m_loginButton;
    QPushButton *m_reloadCaptcha;

    QWidget *m_sidebar;
    QLabel *m_terminalBadge;
    QLabel *m_connectionBadge;
    QLabel *m_syncStatus;
    QLabel *m_listCountBadge;
    QPushButton *m_refreshButton;
    QPushButton *m_fullscreenButton;
    QPushButton *m_logoutButton;
    QListWidget *m_list;
    QLabel *m_title;
    QLabel *m_scopeBadge;
    QLabel *m_typeBadge;
    QLabel *m_metaLabel;
    QWidget *m_mediaStage;
    QLabel *m_imageView = nullptr;
    VideoPanel *m_videoView;
    QLabel *m_emptyState;
    QPlainTextEdit *m_content;
};
