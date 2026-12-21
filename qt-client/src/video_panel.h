#pragma once

#include <QAudioOutput>
#include <QMediaPlayer>
#include <QTemporaryFile>
#include <QTimer>
#include <QVideoSink>
#include <QWidget>

#include <memory>

class QLabel;
class QPushButton;
class QSlider;
class VideoSurface;

class VideoPanel final : public QWidget
{
    Q_OBJECT

public:
    explicit VideoPanel(QWidget *parent = nullptr);

    void showDownloadStatus(const QString &message);
    void playFile(const std::shared_ptr<QTemporaryFile> &file, qint64 startPositionMs = 0);
    void playLive(const QString &ticket = {});
    bool isLive() const { return m_live; }
    qint64 resumePosition() const;
    void stopAndClear();

private:
    void applyPendingSeek();
    void updatePlaybackStatus();
    void updateMuteButton();
    void reconnectLive();

    // Keep the file alive until the player releases its source.
    std::shared_ptr<QTemporaryFile> m_file;
    QAudioOutput m_audio;
    QVideoSink m_sink;
    QMediaPlayer m_player;
    VideoSurface *m_video;
    QLabel *m_status;
    QPushButton *m_playButton;
    QPushButton *m_muteButton;
    QSlider *m_volumeSlider;
    bool m_hasFrame = false;
    qint64 m_pendingSeekMs = 0;
    bool m_startAfterSeek = false;
    int m_seekRetries = 0;
    QTimer m_seekVerifyTimer;
    QTimer m_liveTimer;
    QUrl m_liveSource;
    bool m_live = false;
    int m_liveFrames = 0;
};
