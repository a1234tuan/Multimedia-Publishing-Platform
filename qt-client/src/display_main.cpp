#include <QApplication>
#include <QDir>
#include <QFile>

#include "display_window.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("MultimediaPublishing"));
    app.setApplicationName(QStringLiteral("Multimedia Display"));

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
    DisplayWindow window(token, serverOverride);
    window.show();
    return app.exec();
}
