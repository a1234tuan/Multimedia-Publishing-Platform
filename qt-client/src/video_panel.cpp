#include "video_panel.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QUrl>
#include <QVBoxLayout>
#include <QVideoFrame>
#include <QVideoSink>
#include <utility>

namespace {
QString formatDuration(qint64 ms)
{
    const qint64 totalSeconds = qMax<qint64>(0, ms / 1000);
    const qint64 minutes = totalSeconds / 60;
    const qint64 seconds = totalSeconds % 60;
    return QStringLiteral("%1:%2")
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(seconds, 2, 10, QLatin1Char('0'));
}
}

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
        painter.fillRect(rect(), QColor(0x0b, 0x11, 0x20));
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
    , m_player(this)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_video = new VideoSurface(this);
    m_video->setAccessibleName(QStringLiteral("通知视频画面"));
    m_video->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    layout->addWidget(m_video, 1);

    auto *controlBar = new QWidget(this);
    controlBar->setObjectName(QStringLiteral("videoControlBar"));
    auto *controls = new QHBoxLayout(controlBar);
    controls->setContentsMargins(14, 8, 14, 8);
    controls->setSpacing(10);

    m_status = new QLabel(controlBar);
    m_status->setObjectName(QStringLiteral("videoStatusLabel"));
    m_status->setTextFormat(Qt::PlainText);

    m_playButton = new QPushButton(QStringLiteral("播放"), controlBar);
    m_playButton->setObjectName(QStringLiteral("videoControlButton"));
    m_playButton->setEnabled(false);

    m_muteButton = new QPushButton(QStringLiteral("音量"), controlBar);
    m_muteButton->setObjectName(QStringLiteral("videoControlButton"));
    m_muteButton->setFixedWidth(56);

    m_volumeSlider = new QSlider(Qt::Horizontal, controlBar);
    m_volumeSlider->setObjectName(QStringLiteral("videoVolumeSlider"));
    m_volumeSlider->setRange(0, 100);
    m_volumeSlider->setValue(80);
    m_volumeSlider->setFixedWidth(88);
    m_volumeSlider->setAccessibleName(QStringLiteral("视频音量"));

    controls->addWidget(m_status, 1);
    controls->addWidget(m_muteButton);
    controls->addWidget(m_volumeSlider);
    controls->addWidget(m_playButton);
    layout->addWidget(controlBar);

    m_audio.setVolume(0.8f);
    m_player.setAudioOutput(&m_audio);
    m_player.setVideoSink(&m_sink);
    updateMuteButton();

    m_seekVerifyTimer.setSingleShot(true);
    connect(&m_seekVerifyTimer, &QTimer::timeout, this, [this] {
        if (m_live || !m_file || m_pendingSeekMs <= 0) {
            return;
        }
        if (m_player.position() >= m_pendingSeekMs - 1500) {
            m_pendingSeekMs = 0;
            m_seekRetries = 0;
            updatePlaybackStatus();
            return;
        }
        if (m_seekRetries > 0) {
            applyPendingSeek();
        } else {
            m_pendingSeekMs = 0;
            updatePlaybackStatus();
        }
    });

    m_liveTimer.setSingleShot(true);
    connect(&m_liveTimer, &QTimer::timeout, this, [this] {
        if (!m_live) {
            return;
        }
        if (m_player.source().isEmpty()) {
            m_liveTimer.start(10000);
            m_player.setSource(m_liveSource);
            m_player.play();
        } else {
            reconnectLive();
        }
    });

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
    connect(m_muteButton, &QPushButton::clicked, this, [this] {
        m_audio.setMuted(!m_audio.isMuted());
        updateMuteButton();
    });
    connect(m_volumeSlider, &QSlider::valueChanged, this, [this](int value) {
        m_audio.setVolume(static_cast<float>(value) / 100.0f);
        if (value > 0 && m_audio.isMuted()) {
            m_audio.setMuted(false);
        }
        updateMuteButton();
    });
    connect(&m_player, &QMediaPlayer::playbackStateChanged, this, [this] {
        applyPendingSeek();
        updatePlaybackStatus();
    });
    connect(&m_player, &QMediaPlayer::mediaStatusChanged, this, [this] {
        applyPendingSeek();
        updatePlaybackStatus();
    });
    connect(&m_player, &QMediaPlayer::seekableChanged, this, [this] {
        applyPendingSeek();
    });
    connect(&m_player, &QMediaPlayer::positionChanged, this, [this](qint64 pos) {
        if (!m_live && m_file && m_pendingSeekMs > 0 && !m_seekVerifyTimer.isActive()) {
            applyPendingSeek();
        } else if (!m_live && m_file && m_pendingSeekMs > 0 && pos >= m_pendingSeekMs - 1500) {
            // Confirm seek actually settled when WMF advances past the target.
            if (pos > m_pendingSeekMs + 150) {
                m_pendingSeekMs = 0;
                m_seekRetries = 0;
                m_seekVerifyTimer.stop();
            }
        }
        updatePlaybackStatus();
    });
    connect(&m_player, &QMediaPlayer::durationChanged, this, [this] {
        applyPendingSeek();
        updatePlaybackStatus();
    });
    connect(&m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
        if ((!m_file && !m_live) || !frame.isValid()) {
            return;
        }
        auto image = frame.toImage();
        if (image.isNull()) {
            return;
        }
        m_video->setFrame(std::move(image));
        if (m_live) {
            m_liveTimer.start(6000);
            ++m_liveFrames;
            if (m_liveFrames == 1 || m_liveFrames % 150 == 0) {
                qInfo() << "Live video frames:" << m_liveFrames << frame.size();
            }
        }
        if (!m_hasFrame) {
            m_hasFrame = true;
            if (!m_live && m_pendingSeekMs > 0) {
                applyPendingSeek();
            }
            updatePlaybackStatus();
        }
    });
    connect(&m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &message) {
        if (m_live) {
            reconnectLive();
            return;
        }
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

void VideoPanel::playFile(const std::shared_ptr<QTemporaryFile> &file, qint64 startPositionMs)
{
    stopAndClear();
    m_file = file;
    m_pendingSeekMs = qMax<qint64>(0, startPositionMs);
    m_startAfterSeek = m_pendingSeekMs > 0;
    m_seekRetries = m_pendingSeekMs > 0 ? 4 : 0;
    m_status->setText(m_pendingSeekMs > 0
        ? QStringLiteral("正在恢复至 %1…").arg(formatDuration(m_pendingSeekMs))
        : QStringLiteral("正在打开视频…"));
    m_player.setSource(QUrl::fromLocalFile(file->fileName()));
    if (!m_startAfterSeek) {
        m_player.play();
    } else {
        applyPendingSeek();
    }
}

qint64 VideoPanel::resumePosition() const
{
    if (m_live || !m_file) {
        return -1;
    }
    if (m_pendingSeekMs > 0) {
        return m_pendingSeekMs;
    }
    if (m_player.mediaStatus() == QMediaPlayer::EndOfMedia) {
        return 0;
    }
    const qint64 pos = m_player.position();
    const qint64 dur = m_player.duration();
    if (dur > 0 && pos >= dur - 500) {
        return 0;
    }
    return qMax<qint64>(0, pos);
}

void VideoPanel::applyPendingSeek()
{
    if (m_live || !m_file || m_pendingSeekMs <= 0 || m_seekVerifyTimer.isActive()) {
        return;
    }
    const auto status = m_player.mediaStatus();
    if (status != QMediaPlayer::LoadedMedia
        && status != QMediaPlayer::BufferingMedia
        && status != QMediaPlayer::BufferedMedia) {
        return;
    }
    if (!m_player.isSeekable()) {
        if (m_startAfterSeek) {
            m_startAfterSeek = false;
            m_player.play();
        }
        return;
    }
    const qint64 dur = m_player.duration();
    if (dur > 0 && m_pendingSeekMs >= dur - 500) {
        m_pendingSeekMs = 0;
        m_seekRetries = 0;
        if (m_startAfterSeek) {
            m_startAfterSeek = false;
            m_player.play();
        }
        return;
    }
    if (!m_startAfterSeek && m_player.position() >= m_pendingSeekMs - 1500) {
        m_pendingSeekMs = 0;
        m_seekRetries = 0;
        updatePlaybackStatus();
        return;
    }
    if (m_seekRetries <= 0) {
        m_pendingSeekMs = 0;
        if (m_startAfterSeek) {
            m_startAfterSeek = false;
            m_player.play();
        }
        return;
    }
    --m_seekRetries;
    const bool startNow = m_startAfterSeek;
    m_startAfterSeek = false;
    m_player.setPosition(m_pendingSeekMs);
    if (startNow) {
        m_player.play();
    }
    m_seekVerifyTimer.start(350);
}

void VideoPanel::playLive(const QString &ticket)
{
    QUrl source(QStringLiteral("rtsp://127.0.0.1:8554/live/phone"));
    if (!ticket.isEmpty()) {
        source.setQuery(QStringLiteral("ticket=") + ticket);
    }
    // Each successful poll renews the ticket for a future reconnect.
    if (m_live) {
        m_liveSource = source;
        return;
    }
    stopAndClear();
    m_liveSource = source;
    m_live = true;
    m_playButton->hide();
    m_muteButton->hide();
    m_volumeSlider->hide();
    m_status->setText(QStringLiteral("正在连接手机摄像头…"));
    m_liveTimer.start(0);
}

void VideoPanel::reconnectLive()
{
    m_hasFrame = false;
    m_liveFrames = 0;
    m_player.stop();
    m_player.setSource(QUrl());
    m_video->setFrame({});
    m_status->setText(QStringLiteral("等待手机推流 · 自动重连中"));
    m_liveTimer.start(2000);
}

void VideoPanel::stopAndClear()
{
    if (m_live) {
        m_live = false;
        m_liveSource.clear();
        m_liveTimer.stop();
        m_liveFrames = 0;
        m_playButton->show();
        m_muteButton->show();
        m_volumeSlider->show();
    }
    const auto previousFile = std::move(m_file);
    m_hasFrame = false;
    m_pendingSeekMs = 0;
    m_startAfterSeek = false;
    m_seekRetries = 0;
    m_seekVerifyTimer.stop();
    m_player.stop();
    m_player.setSource(QUrl());
    m_video->setFrame({});
    m_playButton->setText(QStringLiteral("播放"));
    m_playButton->setEnabled(false);
    m_status->clear();
}

void VideoPanel::updatePlaybackStatus()
{
    if (m_live) {
        if (m_hasFrame) {
            m_status->setText(QStringLiteral("直播中 · 手机摄像头"));
        }
        return;
    }
    if (!m_file || m_player.error() != QMediaPlayer::NoError) {
        return;
    }

    const auto state = m_player.playbackState();
    const auto status = m_player.mediaStatus();
    const qint64 pos = m_player.position();
    const qint64 dur = m_player.duration();
    const QString timeText = dur > 0
        ? QStringLiteral("%1 / %2").arg(formatDuration(pos), formatDuration(dur))
        : QStringLiteral("%1 秒").arg(pos / 1000);

    if (status == QMediaPlayer::EndOfMedia) {
        m_status->setText(QStringLiteral("播放完毕 · %1").arg(timeText));
        m_playButton->setText(QStringLiteral("重播"));
        m_playButton->setEnabled(true);
    } else if (state == QMediaPlayer::PausedState) {
        m_status->setText(QStringLiteral("已暂停 · %1").arg(timeText));
        m_playButton->setText(QStringLiteral("播放"));
        m_playButton->setEnabled(true);
    } else if (state == QMediaPlayer::PlayingState) {
        m_playButton->setText(QStringLiteral("暂停"));
        m_playButton->setEnabled(true);
        if (m_hasFrame) {
            m_status->setText(QStringLiteral("正在播放 · %1").arg(timeText));
        }
    }
}

void VideoPanel::updateMuteButton()
{
    const bool muted = m_audio.isMuted() || m_volumeSlider->value() == 0;
    m_muteButton->setText(muted ? QStringLiteral("静音") : QStringLiteral("音量"));
}
