#include "display_window.h"
#include "video_panel.h"

#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTime>
#include <QVBoxLayout>

#include <algorithm>

namespace {
constexpr int syncIntervalMs = 3000;
constexpr int loginPage = 0;
constexpr int displayPage = 1;
}

DisplayWindow::DisplayWindow(const QByteArray &sessionToken, QWidget *parent)
    : QWidget(parent), m_api(QUrl(QStringLiteral("http://127.0.0.1:8080")))
{
    setWindowTitle(QStringLiteral("多媒体信息发布平台 · Qt 展示端"));
    resize(760, 440);

    m_pages = new QStackedWidget(this);
    m_pages->addWidget(createLoginPage());
    m_pages->addWidget(createDisplayPage());
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_pages);

    m_timer.setSingleShot(true);
    m_timer.setInterval(syncIntervalMs);
    connect(&m_timer, &QTimer::timeout, this, &DisplayWindow::refresh);
    connect(&m_api, &PublicationApi::signedIn, this, &DisplayWindow::startDisplay);
    connect(&m_api, &PublicationApi::publicationsReady, this, &DisplayWindow::showPublications);
    connect(&m_api, &PublicationApi::sessionEnded, this, &DisplayWindow::showLogin);
    connect(&m_api, &PublicationApi::imageReady, this, [this](const QUuid &resourceId, const QImage &image) {
        if (resourceId != m_imageId) {
            return;
        }
        m_imageLoading = false;
        m_image = image;
        m_imageView->setAccessibleName(QStringLiteral("通知图片已显示"));
        renderImage();
    });
    connect(&m_api, &PublicationApi::imageFailed, this, [this](const QUuid &resourceId, const QString &message) {
        if (resourceId != m_imageId) {
            return;
        }
        m_imageLoading = false;
        m_imageView->setText(message);
        m_imageView->setAccessibleName(message);
    });
    connect(&m_api, &PublicationApi::videoProgress, this, [this](const QUuid &resourceId, qint64 received, qint64 total) {
        if (resourceId == m_videoId && total > 0) {
            m_videoView->showDownloadStatus(QStringLiteral("正在下载视频 · %1% ").arg(received * 100 / total));
        }
    });
    connect(&m_api, &PublicationApi::videoReady, this,
        [this](const QUuid &resourceId, const std::shared_ptr<QTemporaryFile> &file) {
            if (resourceId == m_videoId) {
                m_videoView->playFile(file);
            }
        });
    connect(&m_api, &PublicationApi::videoFailed, this, [this](const QUuid &resourceId, const QString &message) {
        if (resourceId == m_videoId) {
            m_videoRequested = false;
            m_videoView->showDownloadStatus(message);
        }
    });
    connect(&m_api, &PublicationApi::captchaReady, this, [this](bool enabled, const QByteArray &image) {
        m_reloadCaptcha->setEnabled(true);
        m_answer->setVisible(enabled);
        m_captchaImage->setVisible(enabled);
        QPixmap pixmap;
        if (enabled && !pixmap.loadFromData(image)) {
            m_loginStatus->setText(QStringLiteral("验证码图片无法显示，请换一张"));
            return;
        }
        m_captchaImage->setPixmap(pixmap);
        m_loginButton->setEnabled(true);
    });
    connect(&m_api, &PublicationApi::captchaFailed, this, [this](const QString &message) {
        m_reloadCaptcha->setEnabled(true);
        m_loginStatus->setText(QStringLiteral("获取验证码失败（%1）").arg(message));
    });
    connect(&m_api, &PublicationApi::signInFailed, this, [this](const QString &message) {
        m_loginStatus->setText(QStringLiteral("登录失败（%1）").arg(message));
        loadCaptcha();
    });
    connect(&m_api, &PublicationApi::syncFailed, this, [this](const QString &message) {
        const QString status = m_hasSnapshot ? QStringLiteral("同步失败，当前保留上次内容（%1）")
                                            : QStringLiteral("同步失败（%1）");
        m_syncStatus->setText(status.arg(message));
        finishRefresh();
    });

    if (sessionToken.isEmpty()) {
        showLogin(QStringLiteral("请使用展示账号登录"));
    } else {
        m_api.setSessionToken(sessionToken);
        startDisplay();
    }
}

QWidget *DisplayWindow::createLoginPage()
{
    auto *page = new QWidget;
    auto *pageLayout = new QVBoxLayout(page);
    auto *formBox = new QWidget(page);
    formBox->setMaximumWidth(500);
    auto *form = new QFormLayout(formBox);
    m_username = new QLineEdit;
    m_password = new QLineEdit;
    m_password->setEchoMode(QLineEdit::Password);
    m_answer = new QLineEdit;
    m_answer->setPlaceholderText(QStringLiteral("验证码结果"));
    m_captchaImage = new QLabel;
    m_reloadCaptcha = new QPushButton(QStringLiteral("换一张验证码"));
    m_loginButton = new QPushButton(QStringLiteral("登录展示端"));
    m_loginStatus = new QLabel;
    m_loginStatus->setTextFormat(Qt::PlainText);
    m_loginStatus->setWordWrap(true);

    form->addRow(QStringLiteral("展示账号"), m_username);
    form->addRow(QStringLiteral("密码"), m_password);
    form->addRow(m_captchaImage, m_answer);
    form->addRow(m_reloadCaptcha);
    form->addRow(m_loginStatus);
    form->addRow(m_loginButton);
    pageLayout->addStretch();
    pageLayout->addWidget(formBox, 0, Qt::AlignHCenter);
    pageLayout->addStretch();

    connect(m_reloadCaptcha, &QPushButton::clicked, this, &DisplayWindow::loadCaptcha);
    connect(m_loginButton, &QPushButton::clicked, this, &DisplayWindow::submitLogin);
    connect(m_answer, &QLineEdit::returnPressed, m_loginButton, &QPushButton::click);
    connect(m_password, &QLineEdit::returnPressed, m_loginButton, &QPushButton::click);
    return page;
}

QWidget *DisplayWindow::createDisplayPage()
{
    auto *page = new QWidget;
    auto *pageLayout = new QVBoxLayout(page);
    auto *toolbar = new QHBoxLayout;
    m_syncStatus = new QLabel;
    m_syncStatus->setTextFormat(Qt::PlainText);
    m_refreshButton = new QPushButton(QStringLiteral("立即同步"));
    toolbar->addWidget(m_syncStatus, 1);
    toolbar->addWidget(m_refreshButton);
    pageLayout->addLayout(toolbar);

    auto *splitter = new QSplitter(Qt::Horizontal, page);
    m_list = new QListWidget;
    m_list->setAccessibleName(QStringLiteral("已发布通知"));
    auto *detail = new QWidget;
    auto *detailLayout = new QVBoxLayout(detail);
    m_title = new QLabel;
    m_title->setTextFormat(Qt::PlainText);
    m_title->setWordWrap(true);
    m_imageView = new QLabel;
    m_imageView->setAlignment(Qt::AlignCenter);
    m_imageView->setTextFormat(Qt::PlainText);
    m_imageView->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_imageView->installEventFilter(this);
    m_imageView->hide();
    m_videoView = new VideoPanel(detail);
    m_videoView->hide();
    m_content = new QPlainTextEdit;
    m_content->setAccessibleName(QStringLiteral("通知正文"));
    m_content->setReadOnly(true);
    detailLayout->addWidget(m_title);
    detailLayout->addWidget(m_imageView, 4);
    detailLayout->addWidget(m_videoView, 4);
    detailLayout->addWidget(m_content, 1);
    splitter->addWidget(m_list);
    splitter->addWidget(detail);
    splitter->setSizes({ 255, 475 });
    pageLayout->addWidget(splitter, 1);

    connect(m_refreshButton, &QPushButton::clicked, this, &DisplayWindow::refresh);
    connect(m_list, &QListWidget::currentRowChanged, this, &DisplayWindow::showSelected);
    return page;
}

void DisplayWindow::loadCaptcha()
{
    m_loginButton->setEnabled(false);
    m_reloadCaptcha->setEnabled(false);
    m_answer->clear();
    m_captchaImage->clear();
    m_api.requestCaptcha();
}

void DisplayWindow::submitLogin()
{
    const QString username = m_username->text().trimmed();
    const QString password = m_password->text();
    const QString answer = m_answer->text().trimmed();
    if (username.isEmpty() || password.isEmpty() || (m_answer->isVisible() && answer.isEmpty())) {
        m_loginStatus->setText(QStringLiteral("请填写账号、密码和验证码"));
        return;
    }
    m_loginButton->setEnabled(false);
    m_reloadCaptcha->setEnabled(false);
    m_loginStatus->setText(QStringLiteral("正在登录…"));
    m_api.signIn(username, password, answer);
}

void DisplayWindow::showLogin(const QString &message)
{
    m_timer.stop();
    m_fetching = false;
    m_hasSnapshot = false;
    m_publications.clear();
    m_list->clear();
    showSelected(-1);
    m_password->clear();
    m_loginStatus->setText(message);
    m_pages->setCurrentIndex(loginPage);
    m_username->setFocus();
    loadCaptcha();
}

void DisplayWindow::startDisplay()
{
    m_password->clear();
    m_pages->setCurrentIndex(displayPage);
    m_syncStatus->setText(QStringLiteral("正在同步已发布通知…"));
    refresh();
}

void DisplayWindow::refresh()
{
    if (m_fetching) {
        return;
    }
    m_timer.stop();
    m_fetching = true;
    m_refreshButton->setEnabled(false);
    m_api.fetchPublications();
}

void DisplayWindow::showPublications(const QList<PublicationItem> &publications)
{
    const bool unchanged = std::equal(m_publications.cbegin(), m_publications.cend(),
        publications.cbegin(), publications.cend(), [](const PublicationItem &lhs, const PublicationItem &rhs) {
            return lhs.id == rhs.id && lhs.version == rhs.version;
        });
    if (!unchanged || !m_hasSnapshot) {
        const auto current = m_list->currentRow();
        const QString selectedId = current >= 0 ? m_publications.at(current).id : QString();
        m_publications = publications;

        const QSignalBlocker blockSelection(m_list);
        m_list->clear();
        int nextRow = m_publications.isEmpty() ? -1 : 0;
        for (int index = 0; index < m_publications.size(); ++index) {
            const auto &publication = m_publications.at(index);
            m_list->addItem(publication.title);
            if (publication.id == selectedId) {
                nextRow = index;
            }
        }
        m_list->setCurrentRow(nextRow);
        showSelected(nextRow);
    }
    m_hasSnapshot = true;
    loadSelectedImage();
    loadSelectedVideo();
    m_syncStatus->setText(QStringLiteral("已同步 · %1 条 · %2")
        .arg(m_publications.size()).arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss"))));
    finishRefresh();
}

void DisplayWindow::finishRefresh()
{
    m_fetching = false;
    m_refreshButton->setEnabled(true);
    m_timer.start();
}

void DisplayWindow::showSelected(int row)
{
    if (row < 0 || row >= m_publications.size()) {
        clearImage();
        clearVideo();
        m_title->setText(QStringLiteral("暂无已发布通知"));
        m_content->clear();
        m_content->setMaximumHeight(QWIDGETSIZE_MAX);
        m_content->show();
        return;
    }
    const auto &publication = m_publications.at(row);
    const bool showImage = publication.type == QStringLiteral("image");
    const bool showVideo = publication.type == QStringLiteral("video");
    const QUuid imageId = showImage ? publication.resourceId : QUuid();
    const QUuid videoId = showVideo ? publication.resourceId : QUuid();
    if (imageId != m_imageId) {
        clearImage();
        m_imageId = imageId;
    }
    if (videoId != m_videoId) {
        clearVideo();
        m_videoId = videoId;
    }
    m_title->setText(publication.title);
    m_content->setPlainText(publication.content);
    m_imageView->setVisible(showImage);
    m_videoView->setVisible(showVideo);
    const bool showMedia = showImage || showVideo;
    m_content->setVisible(!showMedia || !publication.content.isEmpty());
    m_content->setMaximumHeight(showMedia ? 100 : QWIDGETSIZE_MAX);
    loadSelectedImage();
    loadSelectedVideo();
}

void DisplayWindow::loadSelectedVideo()
{
    if (m_videoId.isNull() || m_videoRequested) {
        return;
    }
    m_videoRequested = true;
    m_videoView->showDownloadStatus(QStringLiteral("正在下载视频…"));
    m_api.fetchVideo(m_videoId);
}

void DisplayWindow::clearVideo()
{
    if (!m_videoId.isNull()) {
        m_api.cancelVideo();
        m_videoId = QUuid();
        m_videoRequested = false;
        m_videoView->stopAndClear();
    }
    m_videoView->hide();
}

void DisplayWindow::loadSelectedImage()
{
    if (m_imageId.isNull() || !m_image.isNull() || m_imageLoading) {
        return;
    }
    m_imageLoading = true;
    m_imageView->setText(QStringLiteral("正在取图…"));
    m_imageView->setAccessibleName(QStringLiteral("正在取图"));
    m_api.fetchImage(m_imageId);
}

void DisplayWindow::clearImage()
{
    m_api.cancelImage();
    m_imageId = QUuid();
    m_image = QImage();
    m_imageLoading = false;
    m_imageView->clear();
    m_imageView->setAccessibleName({});
    m_imageView->hide();
}

bool DisplayWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_imageView && event->type() == QEvent::Resize) {
        renderImage();
    }
    return QWidget::eventFilter(watched, event);
}

void DisplayWindow::renderImage()
{
    if (m_image.isNull() || m_imageView->size().isEmpty()) {
        return;
    }
    const qreal ratio = m_imageView->devicePixelRatioF();
    auto pixmap = QPixmap::fromImage(m_image.scaled(m_imageView->size() * ratio,
                                                   Qt::KeepAspectRatio, Qt::SmoothTransformation));
    pixmap.setDevicePixelRatio(ratio);
    m_imageView->setPixmap(pixmap);
}
