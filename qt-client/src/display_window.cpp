#include "display_window.h"
#include "video_panel.h"

#include <QDateTime>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QHash>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyle>
#include <QSysInfo>
#include <QTime>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int syncIntervalMs = 3000;
constexpr int heartbeatIntervalMs = 5000;
constexpr int loginPage = 0;
constexpr int displayPage = 1;
const auto defaultServerUrl = QStringLiteral("http://127.0.0.1:8080");
const auto serverSettingKey = QStringLiteral("connection/serverUrl");
const auto terminalNameSettingKey = QStringLiteral("terminal/name");

QString loadInitialTerminalName(const QString &overrideName)
{
    if (!overrideName.isEmpty()) {
        return overrideName.left(80);
    }
    QSettings settings;
    const QString saved = settings.value(terminalNameSettingKey).toString().trimmed();
    if (!saved.isEmpty()) {
        return saved.left(80);
    }
    const QString host = QSysInfo::machineHostName().trimmed();
    return host.isEmpty() ? QStringLiteral("展厅终端-1") : host + QStringLiteral("-终端1");
}

QUrl loadInitialServer(const QString &overrideText)
{
    if (!overrideText.isEmpty()) {
        const QUrl candidate(overrideText, QUrl::StrictMode);
        if (PublicationApi::isValidServerUrl(candidate)) {
            return candidate;
        }
    }
    QSettings settings;
    const QString saved = settings.value(serverSettingKey, defaultServerUrl).toString().trimmed();
    const QUrl candidate(saved, QUrl::StrictMode);
    if (PublicationApi::isValidServerUrl(candidate)) {
        return candidate;
    }
    return QUrl(defaultServerUrl);
}

QString typeShortTag(const QString &type)
{
    if (type == QStringLiteral("live")) {
        return QStringLiteral("[直播]");
    }
    if (type == QStringLiteral("image")) {
        return QStringLiteral("[图片]");
    }
    if (type == QStringLiteral("video")) {
        return QStringLiteral("[视频]");
    }
    return QStringLiteral("[文字]");
}

QString typeFullName(const QString &type)
{
    if (type == QStringLiteral("live")) {
        return QStringLiteral("实时直播");
    }
    if (type == QStringLiteral("image")) {
        return QStringLiteral("图片通知");
    }
    if (type == QStringLiteral("video")) {
        return QStringLiteral("视频通知");
    }
    return QStringLiteral("文字通知");
}

QString formatPublishedTime(const QString &isoTime)
{
    if (isoTime.isEmpty()) {
        return {};
    }
    const QDateTime dt = QDateTime::fromString(isoTime, Qt::ISODateWithMs);
    const QDateTime parsed = dt.isValid() ? dt : QDateTime::fromString(isoTime, Qt::ISODate);
    if (!parsed.isValid()) {
        return {};
    }
    return parsed.toLocalTime().toString(QStringLiteral("MM-dd HH:mm"));
}

void setDynamicProperty(QWidget *widget, const char *name, const QString &value)
{
    widget->setProperty(name, value);
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}
}

DisplayWindow::DisplayWindow(const QByteArray &sessionToken,
                             const QString &serverOverride,
                             const QString &terminalNameOverride,
                             const QString &terminalIdOverride,
                             QWidget *parent)
    : QWidget(parent)
    , m_api(loadInitialServer(serverOverride))
    , m_explicitTerminalId(terminalIdOverride.trimmed())
{
    const QString initialTerminalName = loadInitialTerminalName(terminalNameOverride);
    m_api.setTerminal(m_explicitTerminalId, initialTerminalName);

    setWindowTitle(QStringLiteral("多媒体信息发布平台 · %1").arg(m_api.terminalName()));
    resize(1040, 660);
    setMinimumSize(780, 500);
    applyStyleSheet();

    m_pages = new QStackedWidget(this);
    m_pages->addWidget(createLoginPage());
    m_pages->addWidget(createDisplayPage());
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_pages);

    m_timer.setSingleShot(true);
    m_timer.setInterval(syncIntervalMs);
    connect(&m_timer, &QTimer::timeout, this, [this] { refresh(false); });

    m_heartbeatTimer.setInterval(heartbeatIntervalMs);
    connect(&m_heartbeatTimer, &QTimer::timeout, this, &DisplayWindow::sendHeartbeatNow);
    m_liveLease.setSingleShot(true);
    m_liveLease.setInterval(15000);
    connect(&m_liveLease, &QTimer::timeout, this, &DisplayWindow::syncSelectedLive);

    connect(&m_api, &PublicationApi::signedIn, this, [this] {
        QSettings settings;
        settings.setValue(serverSettingKey, m_api.server().toString());
        settings.setValue(terminalNameSettingKey, m_api.terminalName());
        startDisplay();
    });
    connect(&m_api, &PublicationApi::publicationsReady, this, &DisplayWindow::showPublications);
    connect(&m_api, &PublicationApi::sessionEnded, this, &DisplayWindow::showLogin);
    connect(&m_api, &PublicationApi::imageReady, this, [this](const QUuid &resourceId, const QImage &image) {
        if (resourceId != m_imageId) {
            return;
        }
        m_imageLoading = false;
        m_imageFailed = false;
        m_image = image;
        m_imageView->setAccessibleName(QStringLiteral("通知图片已显示"));
        renderImage();
    });
    connect(&m_api, &PublicationApi::imageFailed, this, [this](const QUuid &resourceId, const QString &message) {
        if (resourceId != m_imageId) {
            return;
        }
        m_imageLoading = false;
        m_imageFailed = true;
        m_imageView->setText(message + QStringLiteral("（可点击“立即同步”重试）"));
        m_imageView->setAccessibleName(message);
    });
    connect(&m_api, &PublicationApi::videoProgress, this, [this](const QUuid &resourceId, qint64 received, qint64 total) {
        if (resourceId == m_videoId && total > 0) {
            m_videoView->showDownloadStatus(QStringLiteral("正在下载视频 · %1%").arg(received * 100 / total));
        }
    });
    connect(&m_api, &PublicationApi::videoReady, this,
        [this](const QUuid &resourceId, const std::shared_ptr<QTemporaryFile> &file) {
            if (resourceId == m_videoId) {
                m_videoFailed = false;
                m_videoView->playFile(file, m_videoPositions.value(resourceId, 0));
            }
        });
    connect(&m_api, &PublicationApi::videoFailed, this, [this](const QUuid &resourceId, const QString &message) {
        if (resourceId == m_videoId) {
            m_videoRequested = false;
            m_videoFailed = true;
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
        m_loginStatus->setText(QStringLiteral("已连接服务端 %1").arg(m_api.server().authority()));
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
        m_disconnected = true;
        ++m_consecutiveFailures;
        setConnectionState(ConnectionState::Offline);
        const QString status = m_hasSnapshot
            ? QStringLiteral("连接中断（第 %1 次），已保留当前内容，3 秒后自动重连 · %2")
                  .arg(m_consecutiveFailures)
                  .arg(message)
            : QStringLiteral("连接中断（第 %1 次），3 秒后自动重连 · %2")
                  .arg(m_consecutiveFailures)
                  .arg(message);
        m_syncStatus->setText(status);
        finishRefresh();
    });

    if (sessionToken.isEmpty()) {
        showLogin(QStringLiteral("请使用展示账号登录"));
    } else {
        m_api.setSessionToken(sessionToken);
        startDisplay();
    }
}

void DisplayWindow::applyStyleSheet()
{
    setStyleSheet(QStringLiteral(R"(
        QWidget {
            font-family: "Microsoft YaHei UI", "Segoe UI", sans-serif;
            font-size: 13px;
            color: #1e293b;
        }
        #loginPage, #displayPage {
            background-color: #f1f5f9;
        }
        #loginCard {
            background-color: #ffffff;
            border: 1px solid #e2e8f0;
            border-radius: 14px;
        }
        #loginTitle {
            font-size: 20px;
            font-weight: 700;
            color: #0f172a;
        }
        #loginSubtitle {
            font-size: 13px;
            color: #64748b;
        }
        #loginStatusLabel {
            color: #475569;
            background-color: #f8fafc;
            border: 1px solid #e2e8f0;
            border-radius: 6px;
            padding: 6px 10px;
        }
        QLineEdit {
            background-color: #ffffff;
            border: 1px solid #cbd5e1;
            border-radius: 6px;
            padding: 7px 10px;
            min-height: 18px;
        }
        QLineEdit:focus {
            border-color: #2563eb;
        }
        #captchaImage {
            background-color: #f8fafc;
            border: 1px solid #e2e8f0;
            border-radius: 6px;
            min-height: 36px;
            min-width: 110px;
        }
        QPushButton {
            background-color: #ffffff;
            color: #1e293b;
            border: 1px solid #cbd5e1;
            border-radius: 6px;
            padding: 6px 14px;
            font-weight: 500;
        }
        QPushButton:hover {
            background-color: #f8fafc;
            border-color: #94a3b8;
        }
        QPushButton:pressed {
            background-color: #e2e8f0;
        }
        QPushButton:disabled {
            color: #94a3b8;
            background-color: #f8fafc;
            border-color: #e2e8f0;
        }
        #primaryButton {
            background-color: #2563eb;
            color: #ffffff;
            border: none;
            padding: 9px 16px;
            font-size: 14px;
            font-weight: 600;
        }
        #primaryButton:hover {
            background-color: #1d4ed8;
        }
        #primaryButton:disabled {
            background-color: #93c5fd;
            color: #ffffff;
        }
        #topBar {
            background-color: #ffffff;
            border-bottom: 1px solid #e2e8f0;
        }
        #brandTitle {
            font-size: 15px;
            font-weight: 700;
            color: #0f172a;
        }
        #terminalBadge {
            background-color: #f1f5f9;
            color: #334155;
            border: 1px solid #cbd5e1;
            border-radius: 11px;
            padding: 3px 10px;
            font-size: 12px;
            font-weight: 600;
        }
        #connectionBadge {
            border-radius: 11px;
            padding: 3px 10px;
            font-size: 12px;
            font-weight: 600;
        }
        #connectionBadge[connState="online"] {
            background-color: #dcfce7;
            color: #15803d;
        }
        #connectionBadge[connState="syncing"] {
            background-color: #fef3c7;
            color: #b45309;
        }
        #connectionBadge[connState="offline"] {
            background-color: #fee2e2;
            color: #b91c1c;
        }
        #syncStatusLabel {
            color: #475569;
            font-size: 12px;
        }
        #sidebarCard, #detailCard {
            background-color: #ffffff;
            border: 1px solid #e2e8f0;
            border-radius: 10px;
        }
        #sectionHeader {
            font-size: 13px;
            font-weight: 700;
            color: #334155;
        }
        #countBadge {
            background-color: #eff6ff;
            color: #1d4ed8;
            border-radius: 9px;
            padding: 1px 8px;
            font-size: 12px;
            font-weight: 600;
        }
        #publicationList {
            border: none;
            background-color: transparent;
            outline: none;
        }
        #publicationList::item {
            border: 1px solid transparent;
            border-radius: 8px;
            padding: 10px 12px;
            margin: 3px 0px;
            color: #1e293b;
        }
        #publicationList::item:hover {
            background-color: #f8fafc;
            border-color: #e2e8f0;
        }
        #publicationList::item:selected {
            background-color: #eff6ff;
            border: 1px solid #bfdbfe;
            border-left: 4px solid #2563eb;
            color: #0f172a;
            font-weight: 600;
        }
        #detailTitle {
            font-size: 18px;
            font-weight: 700;
            color: #0f172a;
        }
        #scopeBadge {
            background-color: #fef3c7;
            color: #92400e;
            border-radius: 10px;
            padding: 2px 10px;
            font-size: 12px;
            font-weight: 600;
        }
        #typeBadge {
            border-radius: 10px;
            padding: 2px 10px;
            font-size: 12px;
            font-weight: 600;
        }
        #typeBadge[mediaType="text"] {
            background-color: #e0f2fe;
            color: #0369a1;
        }
        #typeBadge[mediaType="image"] {
            background-color: #ede9fe;
            color: #6d28d9;
        }
        #typeBadge[mediaType="video"] {
            background-color: #fce7f3;
            color: #be185d;
        }
        #typeBadge[mediaType="live"] {
            background-color: #e0e7ff;
            color: #3730a3;
        }
        #typeBadge[mediaType="alarm"] {
            background-color: #b91c1c;
            color: #ffffff;
            font-weight: 700;
        }
        #publicationList::item:selected:disabled {
            background-color: #fee2e2;
            color: #b91c1c;
            border-left: 4px solid #dc2626;
        }
        #metaLabel {
            color: #64748b;
            font-size: 12px;
        }
        #mediaStage {
            background-color: #0f172a;
            border-radius: 10px;
        }
        #imageViewLabel {
            color: #cbd5e1;
            font-size: 14px;
            padding: 12px;
        }
        #videoControlBar {
            background-color: #1e293b;
            border-bottom-left-radius: 10px;
            border-bottom-right-radius: 10px;
        }
        #videoStatusLabel {
            color: #e2e8f0;
            font-size: 12px;
        }
        #videoControlButton {
            background-color: #334155;
            color: #f8fafc;
            border: 1px solid #475569;
            padding: 4px 12px;
            font-size: 12px;
        }
        #videoControlButton:hover {
            background-color: #475569;
        }
        #videoControlButton:disabled {
            background-color: #1e293b;
            color: #64748b;
            border-color: #334155;
        }
        #contentEdit {
            background-color: #f8fafc;
            border: 1px solid #e2e8f0;
            border-radius: 8px;
            padding: 10px 12px;
            font-size: 14px;
            color: #1e293b;
        }
        #emptyStateLabel {
            color: #64748b;
            font-size: 15px;
            padding: 24px;
        }
        QSplitter::handle {
            background-color: transparent;
            width: 8px;
        }
    )"));
}

QWidget *DisplayWindow::createLoginPage()
{
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("loginPage"));
    auto *pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(24, 24, 24, 24);

    auto *card = new QFrame(page);
    card->setObjectName(QStringLiteral("loginCard"));
    card->setFixedWidth(440);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(30, 28, 30, 28);
    cardLayout->setSpacing(14);

    auto *title = new QLabel(QStringLiteral("多媒体信息发布与同步平台"), card);
    title->setObjectName(QStringLiteral("loginTitle"));
    auto *subtitle = new QLabel(QStringLiteral("Qt 展示终端 · 请使用展示账号连接服务端"), card);
    subtitle->setObjectName(QStringLiteral("loginSubtitle"));
    cardLayout->addWidget(title);
    cardLayout->addWidget(subtitle);

    auto *form = new QFormLayout;
    form->setSpacing(10);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

    m_serverInput = new QLineEdit(m_api.server().toString(), card);
    m_serverInput->setPlaceholderText(QStringLiteral("例如 http://127.0.0.1:8080"));
    m_terminalInput = new QLineEdit(m_api.terminalName(), card);
    m_terminalInput->setMaxLength(80);
    m_terminalInput->setPlaceholderText(QStringLiteral("例如 1号展厅终端"));
    m_username = new QLineEdit(card);
    m_username->setPlaceholderText(QStringLiteral("输入展示账号"));
    m_password = new QLineEdit(card);
    m_password->setEchoMode(QLineEdit::Password);
    m_password->setPlaceholderText(QStringLiteral("输入密码"));
    m_answer = new QLineEdit(card);
    m_answer->setPlaceholderText(QStringLiteral("验证码结果"));
    m_captchaImage = new QLabel(card);
    m_captchaImage->setObjectName(QStringLiteral("captchaImage"));
    m_captchaImage->setAlignment(Qt::AlignCenter);
    m_reloadCaptcha = new QPushButton(QStringLiteral("刷新验证码"), card);
    m_loginButton = new QPushButton(QStringLiteral("登录展示端"), card);
    m_loginButton->setObjectName(QStringLiteral("primaryButton"));
    m_loginStatus = new QLabel(card);
    m_loginStatus->setObjectName(QStringLiteral("loginStatusLabel"));
    m_loginStatus->setTextFormat(Qt::PlainText);
    m_loginStatus->setWordWrap(true);

    auto *captchaRow = new QHBoxLayout;
    captchaRow->setSpacing(8);
    captchaRow->addWidget(m_captchaImage);
    captchaRow->addWidget(m_answer, 1);

    form->addRow(QStringLiteral("服务端"), m_serverInput);
    form->addRow(QStringLiteral("终端名"), m_terminalInput);
    form->addRow(QStringLiteral("账号"), m_username);
    form->addRow(QStringLiteral("密码"), m_password);
    form->addRow(QStringLiteral("验证码"), captchaRow);
    cardLayout->addLayout(form);

    auto *actionRow = new QHBoxLayout;
    actionRow->addStretch();
    actionRow->addWidget(m_reloadCaptcha);
    cardLayout->addLayout(actionRow);
    cardLayout->addWidget(m_loginStatus);
    cardLayout->addWidget(m_loginButton);

    pageLayout->addStretch();
    pageLayout->addWidget(card, 0, Qt::AlignHCenter);
    pageLayout->addStretch();

    connect(m_reloadCaptcha, &QPushButton::clicked, this, &DisplayWindow::loadCaptcha);
    connect(m_serverInput, &QLineEdit::returnPressed, this, &DisplayWindow::loadCaptcha);
    connect(m_loginButton, &QPushButton::clicked, this, &DisplayWindow::submitLogin);
    connect(m_answer, &QLineEdit::returnPressed, m_loginButton, &QPushButton::click);
    connect(m_password, &QLineEdit::returnPressed, m_loginButton, &QPushButton::click);
    return page;
}

QWidget *DisplayWindow::createDisplayPage()
{
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("displayPage"));
    auto *pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);

    auto *topBar = new QFrame(page);
    topBar->setObjectName(QStringLiteral("topBar"));
    auto *toolbar = new QHBoxLayout(topBar);
    toolbar->setContentsMargins(16, 10, 16, 10);
    toolbar->setSpacing(10);

    auto *brand = new QLabel(QStringLiteral("多媒体信息展示终端"), topBar);
    brand->setObjectName(QStringLiteral("brandTitle"));

    m_terminalBadge = new QLabel(topBar);
    m_terminalBadge->setObjectName(QStringLiteral("terminalBadge"));
    m_terminalBadge->setTextFormat(Qt::PlainText);

    m_connectionBadge = new QLabel(QStringLiteral("● 同步中"), topBar);
    m_connectionBadge->setObjectName(QStringLiteral("connectionBadge"));
    setDynamicProperty(m_connectionBadge, "connState", QStringLiteral("syncing"));

    m_syncStatus = new QLabel(topBar);
    m_syncStatus->setObjectName(QStringLiteral("syncStatusLabel"));
    m_syncStatus->setTextFormat(Qt::PlainText);

    m_refreshButton = new QPushButton(QStringLiteral("立即同步"), topBar);
    m_fullscreenButton = new QPushButton(QStringLiteral("全屏展板"), topBar);
    m_logoutButton = new QPushButton(QStringLiteral("退出登录"), topBar);

    toolbar->addWidget(brand);
    toolbar->addWidget(m_terminalBadge);
    toolbar->addWidget(m_connectionBadge);
    toolbar->addWidget(m_syncStatus, 1);
    toolbar->addWidget(m_refreshButton);
    toolbar->addWidget(m_fullscreenButton);
    toolbar->addWidget(m_logoutButton);
    pageLayout->addWidget(topBar);

    auto *body = new QWidget(page);
    auto *bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(14, 14, 14, 14);
    auto *splitter = new QSplitter(Qt::Horizontal, body);
    splitter->setChildrenCollapsible(false);

    m_sidebar = new QFrame(splitter);
    m_sidebar->setObjectName(QStringLiteral("sidebarCard"));
    m_sidebar->setMinimumWidth(240);
    auto *sidebarLayout = new QVBoxLayout(m_sidebar);
    sidebarLayout->setContentsMargins(12, 12, 12, 12);
    sidebarLayout->setSpacing(8);

    auto *listHeader = new QHBoxLayout;
    auto *listTitle = new QLabel(QStringLiteral("已发布通知"), m_sidebar);
    listTitle->setObjectName(QStringLiteral("sectionHeader"));
    m_listCountBadge = new QLabel(QStringLiteral("0"), m_sidebar);
    m_listCountBadge->setObjectName(QStringLiteral("countBadge"));
    listHeader->addWidget(listTitle);
    listHeader->addStretch();
    listHeader->addWidget(m_listCountBadge);
    sidebarLayout->addLayout(listHeader);

    m_list = new QListWidget(m_sidebar);
    m_list->setObjectName(QStringLiteral("publicationList"));
    m_list->setAccessibleName(QStringLiteral("已发布通知"));
    m_list->setWordWrap(true);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setSpacing(2);
    sidebarLayout->addWidget(m_list, 1);

    auto *detail = new QFrame(splitter);
    detail->setObjectName(QStringLiteral("detailCard"));
    auto *detailLayout = new QVBoxLayout(detail);
    detailLayout->setContentsMargins(20, 18, 20, 18);
    detailLayout->setSpacing(12);

    auto *detailHeader = new QHBoxLayout;
    detailHeader->setSpacing(10);
    m_title = new QLabel(detail);
    m_title->setObjectName(QStringLiteral("detailTitle"));
    m_title->setTextFormat(Qt::PlainText);
    m_title->setWordWrap(true);

    m_scopeBadge = new QLabel(QStringLiteral("定向推送"), detail);
    m_scopeBadge->setObjectName(QStringLiteral("scopeBadge"));
    m_scopeBadge->hide();

    m_typeBadge = new QLabel(detail);
    m_typeBadge->setObjectName(QStringLiteral("typeBadge"));
    m_typeBadge->hide();

    m_metaLabel = new QLabel(detail);
    m_metaLabel->setObjectName(QStringLiteral("metaLabel"));
    m_metaLabel->setTextFormat(Qt::PlainText);

    detailHeader->addWidget(m_title, 1);
    detailHeader->addWidget(m_scopeBadge);
    detailHeader->addWidget(m_typeBadge);
    detailHeader->addWidget(m_metaLabel);
    detailLayout->addLayout(detailHeader);

    m_mediaStage = new QFrame(detail);
    m_mediaStage->setObjectName(QStringLiteral("mediaStage"));
    auto *stageLayout = new QVBoxLayout(m_mediaStage);
    stageLayout->setContentsMargins(0, 0, 0, 0);
    stageLayout->setSpacing(0);

    m_imageView = new QLabel(m_mediaStage);
    m_imageView->setObjectName(QStringLiteral("imageViewLabel"));
    m_imageView->setAlignment(Qt::AlignCenter);
    m_imageView->setTextFormat(Qt::PlainText);
    m_imageView->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_imageView->installEventFilter(this);
    m_imageView->hide();

    m_videoView = new VideoPanel(m_mediaStage);
    m_videoView->hide();

    stageLayout->addWidget(m_imageView, 1);
    stageLayout->addWidget(m_videoView, 1);
    m_mediaStage->hide();

    m_emptyState = new QLabel(QStringLiteral("当前暂无已发布通知\n后台发布文字、图片、视频或直播后将自动同步展示"), detail);
    m_emptyState->setObjectName(QStringLiteral("emptyStateLabel"));
    m_emptyState->setAlignment(Qt::AlignCenter);
    m_emptyState->setWordWrap(true);
    m_emptyState->hide();

    m_content = new QPlainTextEdit(detail);
    m_content->setObjectName(QStringLiteral("contentEdit"));
    m_content->setAccessibleName(QStringLiteral("通知正文"));
    m_content->setReadOnly(true);

    detailLayout->addWidget(m_mediaStage, 5);
    detailLayout->addWidget(m_emptyState, 1);
    detailLayout->addWidget(m_content, 1);

    splitter->addWidget(m_sidebar);
    splitter->addWidget(detail);
    splitter->setSizes({ 280, 720 });
    bodyLayout->addWidget(splitter, 1);
    pageLayout->addWidget(body, 1);

    connect(m_refreshButton, &QPushButton::clicked, this, [this] { refresh(true); });
    connect(m_fullscreenButton, &QPushButton::clicked, this, [this] { setFullscreenMode(!m_fullscreen); });
    connect(m_logoutButton, &QPushButton::clicked, this, &DisplayWindow::signOutToLogin);
    connect(m_list, &QListWidget::currentRowChanged, this, &DisplayWindow::showSelected);
    return page;
}

bool DisplayWindow::applyServerInput()
{
    const QString text = m_serverInput->text().trimmed();
    const QUrl url(text, QUrl::StrictMode);
    QString error;
    if (!PublicationApi::isValidServerUrl(url, &error)) {
        m_loginStatus->setText(error);
        return false;
    }
    m_api.setServer(url);
    return true;
}

bool DisplayWindow::applyTerminalInput()
{
    const QString name = m_terminalInput->text().trimmed();
    if (name.isEmpty()) {
        m_loginStatus->setText(QStringLiteral("请填写终端名称（例如 1号展厅终端）"));
        return false;
    }
    m_api.setTerminal(m_explicitTerminalId, name);
    return true;
}

void DisplayWindow::loadCaptcha()
{
    if (!applyServerInput()) {
        m_loginButton->setEnabled(false);
        m_reloadCaptcha->setEnabled(true);
        return;
    }
    m_loginButton->setEnabled(false);
    m_reloadCaptcha->setEnabled(false);
    m_answer->clear();
    m_captchaImage->clear();
    m_loginStatus->setText(QStringLiteral("正在连接 %1 …").arg(m_api.server().authority()));
    m_api.requestCaptcha();
}

void DisplayWindow::submitLogin()
{
    if (!applyServerInput() || !applyTerminalInput()) {
        return;
    }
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

void DisplayWindow::signOutToLogin()
{
    m_api.signOut();
    showLogin(QStringLiteral("已退出当前会话，可重新登录或切换服务端"));
}

void DisplayWindow::showLogin(const QString &message)
{
    if (m_fullscreen) {
        setFullscreenMode(false);
    }
    m_timer.stop();
    m_heartbeatTimer.stop();
    m_liveLease.stop();
    m_reportedTitle.clear();
    m_lastMediaId.clear();
    m_videoPositions.clear();
    m_fetching = false;
    m_hasSnapshot = false;
    m_disconnected = false;
    m_consecutiveFailures = 0;
    m_publications.clear();
    m_list->setEnabled(true);
    m_list->clear();
    m_listCountBadge->setText(QStringLiteral("0"));
    showSelected(-1);
    m_password->clear();
    m_serverInput->setText(m_api.server().toString());
    m_terminalInput->setText(m_api.terminalName());
    m_loginStatus->setText(message);
    m_pages->setCurrentIndex(loginPage);
    m_username->setFocus();
    loadCaptcha();
}

void DisplayWindow::startDisplay()
{
    m_password->clear();
    m_disconnected = false;
    m_consecutiveFailures = 0;
    m_reportedTitle.clear();
    setWindowTitle(QStringLiteral("多媒体信息发布平台 · %1").arg(m_api.terminalName()));
    m_terminalBadge->setText(QStringLiteral("终端：%1").arg(m_api.terminalName()));
    m_pages->setCurrentIndex(displayPage);
    setConnectionState(ConnectionState::Syncing);
    m_syncStatus->setText(QStringLiteral("正在同步 %1 的已发布通知…").arg(m_api.server().authority()));
    sendHeartbeatNow();
    m_heartbeatTimer.start();
    refresh(true);
}

QString DisplayWindow::currentDisplayedTitle() const
{
    const int row = m_list->currentRow();
    if (row >= 0 && row < m_publications.size()) {
        return m_publications.at(row).title;
    }
    return {};
}

void DisplayWindow::sendHeartbeatNow()
{
    if (m_pages->currentIndex() != displayPage) {
        return;
    }
    const QString title = currentDisplayedTitle();
    if (m_api.sendHeartbeat(title)) {
        m_reportedTitle = title;
    }
}

void DisplayWindow::refresh(bool manual)
{
    if (m_fetching) {
        return;
    }
    if (manual) {
        m_imageFailed = false;
        m_videoFailed = false;
    }
    m_timer.stop();
    m_fetching = true;
    m_refreshButton->setEnabled(false);
    if (!m_disconnected) {
        setConnectionState(ConnectionState::Syncing);
    }
    m_api.fetchPublications();
}

void DisplayWindow::showPublications(const QList<PublicationItem> &publications)
{
    const bool wasDisconnected = m_disconnected;
    m_disconnected = false;
    m_consecutiveFailures = 0;
    if (wasDisconnected) {
        m_imageFailed = false;
        m_videoFailed = false;
    }
    setConnectionState(ConnectionState::Online);
    m_liveLease.start();

    const bool unchanged = std::equal(m_publications.cbegin(), m_publications.cend(),
        publications.cbegin(), publications.cend(), [](const PublicationItem &lhs, const PublicationItem &rhs) {
            return lhs.id == rhs.id && lhs.version == rhs.version && lhs.targeted == rhs.targeted
                && lhs.publishedAt == rhs.publishedAt && lhs.alarm == rhs.alarm;
        });
    if (!unchanged || !m_hasSnapshot) {
        const auto current = m_list->currentRow();
        const QString selectedId = current >= 0 ? m_publications.at(current).id : QString();
        const bool wasAlarm = current >= 0 && m_publications.at(current).alarm;
        // The feed is newest first. Only newly visible or republished ordinary
        // streams can take focus outside an alarm.
        QHash<QString, QString> previousLive;
        for (const auto &old : std::as_const(m_publications)) {
            if (old.type == QStringLiteral("live")) {
                previousLive.insert(old.id, old.publishedAt);
            }
        }
        m_publications = publications;

        const QSignalBlocker blockSelection(m_list);
        m_list->clear();
        int alarmRow = -1;
        int selectedRow = -1;
        int mediaRow = -1;
        int firstLive = -1;
        int newLive = -1;
        for (int index = 0; index < m_publications.size(); ++index) {
            const auto &publication = m_publications.at(index);
            const QString timeStr = formatPublishedTime(publication.publishedAt);
            const QString subLine = timeStr.isEmpty()
                ? QStringLiteral("版本 v%1").arg(publication.version)
                : QStringLiteral("v%1 · %2").arg(publication.version).arg(timeStr);
            const QString scopePrefix = publication.targeted ? QStringLiteral("[定向] ") : QString();
            const QString label = QStringLiteral("%1%2 %3\n%4")
                .arg(scopePrefix, publication.alarm ? QStringLiteral("[告警]") : typeShortTag(publication.type),
                     publication.title, subLine);
            m_list->addItem(label);
            if (publication.id == selectedId) {
                selectedRow = index;
            }
            if (publication.alarm) {
                if (alarmRow < 0) alarmRow = index;
            } else if (publication.type == QStringLiteral("live")) {
                if (firstLive < 0) {
                    firstLive = index;
                }
                if (newLive < 0 && (!previousLive.contains(publication.id)
                    || previousLive.value(publication.id) != publication.publishedAt)) {
                    newLive = index;
                }
            } else if (publication.id == m_lastMediaId) {
                mediaRow = index;
            }
        }
        // Remember the original media across both alarm and ordinary live overlays.
        // A withdrawn or retargeted item must never be resurrected from the cache.
        if (mediaRow < 0) m_lastMediaId.clear();
        int nextRow = m_publications.isEmpty() ? -1 : 0;
        if (alarmRow >= 0) {
            nextRow = alarmRow;
        } else if (wasAlarm && firstLive >= 0) {
            nextRow = firstLive;
        } else if (newLive >= 0) {
            nextRow = newLive;
        } else if (selectedRow >= 0) {
            nextRow = selectedRow;
        } else if (firstLive >= 0) {
            nextRow = firstLive;
        } else if (mediaRow >= 0) {
            nextRow = mediaRow;
        }
        m_list->setEnabled(alarmRow < 0);
        m_list->setToolTip(alarmRow < 0 ? QString() : QStringLiteral("告警期间锁定画面，解除后自动恢复"));
        m_listCountBadge->setText(QString::number(m_publications.size()));
        m_list->setCurrentRow(nextRow);
        showSelected(nextRow);
        for (auto it = m_videoPositions.begin(); it != m_videoPositions.end();) {
            const bool stillPublished = std::any_of(m_publications.cbegin(), m_publications.cend(),
                [&](const PublicationItem &item) {
                    return item.type == QStringLiteral("video") && item.resourceId == it.key();
                });
            if (stillPublished) {
                ++it;
            } else {
                it = m_videoPositions.erase(it);
            }
        }
    } else {
        m_publications = publications;
        syncSelectedLive();
    }
    m_hasSnapshot = true;
    loadSelectedImage();
    loadSelectedVideo();

    const QString timeNow = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
    const QString prefix = wasDisconnected ? QStringLiteral("已恢复连接") : QStringLiteral("已同步");
    m_syncStatus->setText(QStringLiteral("%1 · %2 · 共 %3 条 · %4")
        .arg(prefix, m_api.server().authority())
        .arg(m_publications.size())
        .arg(timeNow));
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
        m_scopeBadge->hide();
        m_typeBadge->hide();
        m_metaLabel->clear();
        m_mediaStage->hide();
        m_content->clear();
        m_content->hide();
        m_emptyState->show();
        if (m_pages->currentIndex() == displayPage && !m_reportedTitle.isEmpty()) {
            sendHeartbeatNow();
        }
        return;
    }
    m_emptyState->hide();
    const auto &publication = m_publications.at(row);
    const bool showImage = publication.type == QStringLiteral("image");
    const bool showVideo = publication.type == QStringLiteral("video");
    const bool showLive = publication.type == QStringLiteral("live");
    if (!showLive) m_lastMediaId = publication.id;
    const QUuid imageId = showImage ? publication.resourceId : QUuid();
    const QUuid videoId = showVideo ? publication.resourceId : QUuid();
    if (imageId != m_imageId) {
        clearImage();
        m_imageId = imageId;
    }
    if (videoId != m_videoId || (m_videoView->isLive() && !showLive)) {
        clearVideo();
        m_videoId = videoId;
    }
    m_title->setText(publication.title);
    m_scopeBadge->setVisible(publication.targeted);
    m_typeBadge->setText(publication.alarm ? QStringLiteral("高温告警 · 画面锁定") : typeFullName(publication.type));
    setDynamicProperty(m_typeBadge, "mediaType", publication.alarm ? QStringLiteral("alarm") : publication.type);
    m_typeBadge->show();

    const QString timeStr = formatPublishedTime(publication.publishedAt);
    m_metaLabel->setText(timeStr.isEmpty()
        ? QStringLiteral("版本 v%1").arg(publication.version)
        : QStringLiteral("v%1 · 发布于 %2").arg(publication.version).arg(timeStr));

    m_content->setPlainText(publication.content);
    const bool showMedia = showImage || showVideo || showLive;
    m_mediaStage->setVisible(showMedia);
    m_imageView->setVisible(showImage);
    m_videoView->setVisible(showVideo || showLive);
    m_content->setVisible(!showMedia || !publication.content.isEmpty());
    m_content->setMaximumHeight(showMedia ? 110 : QWIDGETSIZE_MAX);
    loadSelectedImage();
    loadSelectedVideo();
    syncSelectedLive();
    if (m_pages->currentIndex() == displayPage && publication.title != m_reportedTitle) {
        sendHeartbeatNow();
    }
}

void DisplayWindow::syncSelectedLive()
{
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_publications.size() || m_publications.at(row).type != QStringLiteral("live")) {
        return;
    }
    if (!m_liveLease.isActive()) {
        m_videoView->stopAndClear();
        m_videoView->showDownloadStatus(QStringLiteral("直播授权已过期，等待重新同步"));
        return;
    }
    m_videoView->playLive(m_publications.at(row).liveTicket);
}

void DisplayWindow::loadSelectedVideo()
{
    if (m_videoId.isNull() || m_videoRequested || m_videoFailed) {
        return;
    }
    m_videoRequested = true;
    m_videoView->showDownloadStatus(QStringLiteral("正在下载视频…"));
    m_api.fetchVideo(m_videoId);
}

void DisplayWindow::clearVideo()
{
    if (!m_videoId.isNull()) {
        const qint64 pos = m_videoView->resumePosition();
        if (pos > 0) {
            m_videoPositions.insert(m_videoId, pos);
        } else if (pos == 0) {
            m_videoPositions.remove(m_videoId);
        }
    }
    if (!m_videoId.isNull() || m_videoView->isLive()) {
        m_api.cancelVideo();
        m_videoId = QUuid();
        m_videoRequested = false;
        m_videoFailed = false;
        m_videoView->stopAndClear();
    }
    m_videoView->hide();
}

void DisplayWindow::loadSelectedImage()
{
    if (m_imageId.isNull() || !m_image.isNull() || m_imageLoading || m_imageFailed) {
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
    m_imageFailed = false;
    m_imageView->clear();
    m_imageView->setAccessibleName({});
    m_imageView->hide();
}

void DisplayWindow::setConnectionState(ConnectionState state)
{
    switch (state) {
    case ConnectionState::Online:
        m_connectionBadge->setText(QStringLiteral("● 已连接"));
        setDynamicProperty(m_connectionBadge, "connState", QStringLiteral("online"));
        break;
    case ConnectionState::Syncing:
        m_connectionBadge->setText(QStringLiteral("● 同步中"));
        setDynamicProperty(m_connectionBadge, "connState", QStringLiteral("syncing"));
        break;
    case ConnectionState::Offline:
        m_connectionBadge->setText(QStringLiteral("● 连接断开"));
        setDynamicProperty(m_connectionBadge, "connState", QStringLiteral("offline"));
        break;
    }
}

void DisplayWindow::setFullscreenMode(bool enabled)
{
    m_fullscreen = enabled;
    m_sidebar->setVisible(!enabled);
    m_fullscreenButton->setText(enabled ? QStringLiteral("退出全屏") : QStringLiteral("全屏展板"));
    if (enabled) {
        showFullScreen();
    } else {
        showNormal();
    }
}

bool DisplayWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_imageView && event->type() == QEvent::Resize) {
        renderImage();
    }
    return QWidget::eventFilter(watched, event);
}

void DisplayWindow::keyPressEvent(QKeyEvent *event)
{
    if (m_pages->currentIndex() == displayPage) {
        if (event->key() == Qt::Key_F11) {
            setFullscreenMode(!m_fullscreen);
            return;
        }
        if (event->key() == Qt::Key_Escape && m_fullscreen) {
            setFullscreenMode(false);
            return;
        }
    }
    QWidget::keyPressEvent(event);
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
