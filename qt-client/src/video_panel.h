#pragma once

#include <QAudioOutput>
#include <QMediaPlayer>
#include <QTemporaryFile>
#include <QVideoSink>
#include <QWidget>

#include <memory>

class QLabel;
class QPushButton;
class VideoSurface;

class VideoPanel final : public QWidget
{
public:
    explicit VideoPanel(QWidget *parent = nullptr);

    void showDownloadStatus(const QString &message);
    void playFile(const std::shared_ptr<QTemporaryFile> &file);
    void stopAndClear();

private:
    void updatePlaybackStatus();

    // Keep the file alive until the player releases its source.
    std::shared_ptr<QTemporaryFile> m_file;
    QAudioOutput m_audio;
    QVideoSink m_sink;
    QMediaPlayer m_player;
    VideoSurface *m_video;
    QLabel *m_status;
    QPushButton *m_playButton;
    bool m_hasFrame = false;
};
