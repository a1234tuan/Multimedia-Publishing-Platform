#pragma once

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
public:
    explicit DisplayWindow(const QByteArray &sessionToken = {}, QWidget *parent = nullptr);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QWidget *createLoginPage();
    QWidget *createDisplayPage();
    void loadCaptcha();
    void submitLogin();
    void showLogin(const QString &message);
    void startDisplay();
    void refresh();
    void showPublications(const QList<PublicationItem> &publications);
    void finishRefresh();
    void showSelected(int row);
    void loadSelectedImage();
    void clearImage();
    void renderImage();
    void loadSelectedVideo();
    void clearVideo();

    PublicationApi m_api;
    QTimer m_timer;
    QList<PublicationItem> m_publications;
    QUuid m_imageId;
    QImage m_image;
    bool m_imageLoading = false;
    QUuid m_videoId;
    bool m_videoRequested = false;
    bool m_fetching = false;
    bool m_hasSnapshot = false;

    QStackedWidget *m_pages;
    QLineEdit *m_username;
    QLineEdit *m_password;
    QLineEdit *m_answer;
    QLabel *m_captchaImage;
    QLabel *m_loginStatus;
    QPushButton *m_loginButton;
    QPushButton *m_reloadCaptcha;
    QListWidget *m_list;
    QLabel *m_title;
    QLabel *m_imageView = nullptr;
    VideoPanel *m_videoView;
    QPlainTextEdit *m_content;
    QLabel *m_syncStatus;
    QPushButton *m_refreshButton;
};
