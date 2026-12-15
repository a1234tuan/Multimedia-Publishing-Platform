#include "video_panel.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QVideoFrame>
#include <QVideoSink>
#include <utility>

class VideoSurface final : public QWidget
{
public:
    using QWidget::QWidget;

    void setFrame(QImage frame)
    {
        m_frame = std::move(frame);
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Qt::black);
        if (m_frame.isNull()) {
            return;
        }
        const QSize fitted = m_frame.size().scaled(size(), Qt::KeepAspectRatio);
        const QPoint origin((width() - fitted.width()) / 2, (height() - fitted.height()) / 2);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(QRect(origin, fitted), m_frame);
    }

private:
    QImage m_frame;
};

VideoPanel::VideoPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    m_video = new VideoSurface(this);
    m_video->setAccessibleName(QStringLiteral("通知视频画面"));
    m_video->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    layout->addWidget(m_video, 1);

    auto *controls = new QHBoxLayout;
    m_status = new QLabel(this);
    m_status->setTextFormat(Qt::PlainText);
    m_playButton = new QPushButton(QStringLiteral("播放"), this);
    m_playButton->setEnabled(false);
    controls->addWidget(m_status, 1);
    controls->addWidget(m_playButton);
    layout->addLayout(controls);

    m_player.setAudioOutput(&m_audio);
    m_player.setVideoSink(&m_sink);
    connect(m_playButton, &QPushButton::clicked, this, [this] {
        if (m_player.isPlaying()) {
            m_player.pause();
        } else {
            if (m_player.mediaStatus() == QMediaPlayer::EndOfMedia) {
                m_player.setPosition(0);
            }
            m_player.play();
        }
    });
    connect(&m_player, &QMediaPlayer::playbackStateChanged, this, &VideoPanel::updatePlaybackStatus);
    connect(&m_player, &QMediaPlayer::mediaStatusChanged, this, &VideoPanel::updatePlaybackStatus);
    connect(&m_player, &QMediaPlayer::positionChanged, this, &VideoPanel::updatePlaybackStatus);
    connect(&m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
        if (!m_file || !frame.isValid()) {
            return;
        }
        auto image = frame.toImage();
        if (image.isNull()) {
            return;
        }
        m_video->setFrame(std::move(image));
        if (!m_hasFrame) {
            m_hasFrame = true;
            updatePlaybackStatus();
        }
    });
    connect(&m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &message) {
        if (m_file) {
            m_playButton->setEnabled(false);
            m_status->setText(QStringLiteral("视频播放失败（%1）").arg(message));
        }
    });
}

void VideoPanel::showDownloadStatus(const QString &message)
{
    m_status->setText(message);
}

void VideoPanel::playFile(const std::shared_ptr<QTemporaryFile> &file)
{
    stopAndClear();
    m_file = file;
    m_status->setText(QStringLiteral("正在打开视频…"));
    m_player.setSource(QUrl::fromLocalFile(file->fileName()));
    m_player.play();
}

void VideoPanel::stopAndClear()
{
    const auto previousFile = std::move(m_file);
    m_hasFrame = false;
    m_player.stop();
    m_player.setSource(QUrl());
    m_video->setFrame({});
    m_playButton->setText(QStringLiteral("播放"));
    m_playButton->setEnabled(false);
    m_status->clear();
}

void VideoPanel::updatePlaybackStatus()
{
    if (!m_file || m_player.error() != QMediaPlayer::NoError) {
        return;
    }

    const auto state = m_player.playbackState();
    const auto status = m_player.mediaStatus();
    if (status == QMediaPlayer::EndOfMedia) {
        m_status->setText(QStringLiteral("视频播放完毕"));
        m_playButton->setText(QStringLiteral("重播"));
        m_playButton->setEnabled(true);
    } else if (state == QMediaPlayer::PausedState) {
        m_status->setText(QStringLiteral("视频已暂停"));
        m_playButton->setText(QStringLiteral("播放"));
        m_playButton->setEnabled(true);
    } else if (state == QMediaPlayer::PlayingState) {
        m_playButton->setText(QStringLiteral("暂停"));
        m_playButton->setEnabled(true);
        if (m_hasFrame) {
            m_status->setText(QStringLiteral("正在播放视频 · %1 秒").arg(m_player.position() / 1000));
        }
    }
}
