#include <QApplication>
#include <QDir>
#include <QFile>

#include "display_window.h"
#include "video_panel.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("MultimediaPublishing"));
    app.setApplicationName(QStringLiteral("Multimedia Display"));

    if (app.arguments().contains(QStringLiteral("--live-preview"))) {
        qputenv("QT_MEDIA_BACKEND", "ffmpeg");
        VideoPanel preview;
        preview.setWindowTitle(QStringLiteral("手机摄像头 · Qt 实时预览"));
        preview.resize(960, 580);
        preview.show();
        preview.playLive();
        return app.exec();
    }

#ifdef Q_OS_WIN
    // Media Foundation avoids the FFmpeg audio resampling failure found on the Windows demo machine.
    if (!qEnvironmentVariableIsSet("QT_MEDIA_BACKEND")) {
        for (const auto &path : app.libraryPaths()) {
            if (QFile::exists(QDir(path).filePath(QStringLiteral("multimedia/windowsmediaplugin.dll")))) {
                qputenv("QT_MEDIA_BACKEND", "windows");
                break;
            }
        }
    }
#endif

    const auto token = qgetenv("RUOYI_DISPLAY_TOKEN").trimmed();
    qunsetenv("RUOYI_DISPLAY_TOKEN");
    const auto serverOverride = QString::fromUtf8(qgetenv("RUOYI_DISPLAY_SERVER")).trimmed();
    const auto terminalName = QString::fromUtf8(qgetenv("RUOYI_TERMINAL_NAME")).trimmed();
    const auto terminalId = QString::fromUtf8(qgetenv("RUOYI_TERMINAL_ID")).trimmed();
    DisplayWindow window(token, serverOverride, terminalName, terminalId);
    window.show();
    return app.exec();
}
