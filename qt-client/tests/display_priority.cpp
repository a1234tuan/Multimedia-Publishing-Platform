#include "display_window.h"
#include "video_panel.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QMediaPlayer>
#include <QProcess>
#include <QPushButton>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

class DisplayPriorityTest : public QObject
{
    Q_OBJECT

    static QJsonObject item(const QString &id, bool live = false, bool alarm = false)
    {
        QJsonObject row{{"id", id}, {"title", id}, {"content", "body"}, {"version", 1},
                        {"type", live ? "live" : "text"}, {"publishedAt", "2026-12-21T08:00:00Z"}};
        if (live) {
            row.insert("liveTicket", QString(32, '0'));
            row.insert("alarm", alarm);
        }
        return row;
    }

private slots:
    void priorityAndRecovery()
    {
        // Use real HTTP polling and selection signals, without a database, login or camera.
        const auto first = item("first");
        const auto chosen = item("chosen");
        auto ordinary = item("ordinary", true);
        const auto alarm = item("sensor", true, true);
        QJsonArray feed{first, chosen};
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server, &QTcpServer::newConnection, this, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [socket, &feed] {
                if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n")) return;
                const auto request = socket->readAll();
                QJsonObject result{{"code", 200}};
                if (request.startsWith("GET /api/display/publications?")) result.insert("data", feed);
                const auto body = QJsonDocument(result).toJson(QJsonDocument::Compact);
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                              + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });

        DisplayWindow window("test", QString("http://127.0.0.1:%1").arg(server.serverPort()), "test", "test");
        window.show();
        auto *list = window.findChild<QListWidget *>("publicationList");
        auto *title = window.findChild<QLabel *>("detailTitle");
        auto *badge = window.findChild<QLabel *>("typeBadge");
        QPushButton *refresh = nullptr;
        for (auto *button : window.findChildren<QPushButton *>()) {
            if (button->text() == QStringLiteral("立即同步")) refresh = button;
        }
        QVERIFY(list && title && badge && refresh);
        QTRY_COMPARE(list->count(), 2);
        list->setCurrentRow(1);
        QCOMPARE(title->text(), "chosen");

        auto sync = [&](QJsonArray rows) {
            feed = rows;
            refresh->click();
            return QTest::qWaitFor([&] { return refresh->isEnabled(); }, 2000)
                && list->count() == rows.size();
        };
        QVERIFY(sync({alarm, first, chosen}));
        QCOMPARE(title->text(), "sensor");
        QVERIFY(!list->isEnabled());
        QVERIFY(badge->text().contains(QStringLiteral("锁定")));

        // Older live newly targeted to us, then an explicit republish at the top.
        QVERIFY(sync({alarm, ordinary, first, chosen}));
        QCOMPARE(title->text(), "sensor");
        ordinary.insert("publishedAt", "2026-12-21T09:00:00Z");
        QVERIFY(sync({ordinary, alarm, first, chosen}));
        QCOMPARE(title->text(), "sensor");
        QVERIFY(!list->isEnabled());
        QVERIFY(sync({ordinary, first, chosen}));
        QCOMPARE(title->text(), "ordinary");
        QVERIFY(list->isEnabled());
        QVERIFY(sync({first, chosen}));
        QCOMPARE(title->text(), "chosen");

        // No live left on recovery. The old selection moves to another row.
        QVERIFY(sync({alarm, first, chosen}));
        QVERIFY(sync({item("added"), first, chosen}));
        QCOMPARE(title->text(), "chosen");
        QVERIFY(sync({alarm, first, chosen}));
        QVERIFY(sync({alarm, first}));
        QVERIFY(sync({first}));
        QCOMPARE(title->text(), "first");
        QVERIFY(sync({alarm}));
        QVERIFY(sync({}));
        QVERIFY(list->isEnabled());
        QCOMPARE(list->currentRow(), -1);
    }

    void videoResumeAcrossAlarm()
    {
        QTemporaryDir tempDir;
        QString mp4Path = qEnvironmentVariable("TEST_MP4_PATH");
        if (mp4Path.isEmpty() || !QFile::exists(mp4Path)) {
            mp4Path = tempDir.filePath(QStringLiteral("sample.mp4"));
            const int exitCode = QProcess::execute(
                QStringLiteral("ffmpeg"),
                {QStringLiteral("-y"), QStringLiteral("-loglevel"), QStringLiteral("error"),
                 QStringLiteral("-f"), QStringLiteral("lavfi"),
                 QStringLiteral("-i"), QStringLiteral("color=c=blue:s=320x180:r=15:d=40"),
                 QStringLiteral("-c:v"), QStringLiteral("libx264"),
                 QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                 QStringLiteral("-g"), QStringLiteral("15"),
                 QStringLiteral("-movflags"), QStringLiteral("+faststart"),
                 mp4Path});
            if (exitCode != 0 || !QFile::exists(mp4Path)) {
                QSKIP("No test MP4 available and ffmpeg could not generate one.");
            }
        }
        QFile mp4File(mp4Path);
        QVERIFY(mp4File.open(QIODevice::ReadOnly));
        const QByteArray mp4Bytes = mp4File.readAll();
        QVERIFY(mp4Bytes.size() > 1024);

        const QString resourceUuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QJsonObject videoRow{
            {"id", "vid1"}, {"title", "demo-mp4"}, {"content", ""}, {"version", 1},
            {"type", "video"}, {"resourceId", resourceUuid},
            {"publishedAt", "2026-12-21T08:00:00Z"}
        };
        const auto alarmRow = item("sensor", true, true);
        QJsonArray feed{videoRow};

        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server, &QTcpServer::newConnection, this, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [socket, &feed, &mp4Bytes, resourceUuid] {
                if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n")) return;
                const auto request = socket->readAll();
                if (request.startsWith("GET /api/display/assets/" + resourceUuid.toUtf8())) {
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: video/mp4\r\nConnection: close\r\nContent-Length: "
                                  + QByteArray::number(mp4Bytes.size()) + "\r\n\r\n" + mp4Bytes);
                    socket->disconnectFromHost();
                    return;
                }
                QJsonObject result{{"code", 200}};
                if (request.startsWith("GET /api/display/publications?")) result.insert("data", feed);
                const auto body = QJsonDocument(result).toJson(QJsonDocument::Compact);
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                              + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });

        DisplayWindow window("test", QString("http://127.0.0.1:%1").arg(server.serverPort()), "test", "test");
        window.show();
        auto *list = window.findChild<QListWidget *>("publicationList");
        auto *title = window.findChild<QLabel *>("detailTitle");
        auto *panel = window.findChild<VideoPanel *>();
        auto *player = panel ? panel->findChild<QMediaPlayer *>() : nullptr;
        QPushButton *refresh = nullptr;
        for (auto *button : window.findChildren<QPushButton *>()) {
            if (button->text() == QStringLiteral("立即同步")) refresh = button;
        }
        QVERIFY(list && title && panel && player && refresh);

        auto sync = [&](QJsonArray rows) {
            feed = rows;
            refresh->click();
            return QTest::qWaitFor([&] { return refresh->isEnabled(); }, 2000)
                && list->count() == rows.size();
        };

        // 1. Wait for MP4 playback to genuinely start (BufferedMedia + >200ms), then seek to 30 seconds.
        QTRY_VERIFY_WITH_TIMEOUT(player->playbackState() == QMediaPlayer::PlayingState
            && player->mediaStatus() == QMediaPlayer::BufferedMedia
            && player->duration() >= 35000 && player->isSeekable()
            && player->position() >= 200, 8000);
        player->setPosition(30000);
        QTRY_VERIFY_WITH_TIMEOUT(player->position() >= 29500, 4000);
        QTest::qWait(400);
        const qint64 savedPos = player->position();
        QVERIFY2(savedPos >= 29500, qPrintable(QString("Expected >=29500ms, got %1").arg(savedPos)));

        // 2. High-temperature alarm interrupts the MP4.
        QVERIFY(sync({alarmRow, videoRow}));
        QCOMPARE(title->text(), "sensor");
        QVERIFY(panel->isLive());
        QTest::qWait(300);

        // 3. Alarm recovers -> MP4 must resume near 30 seconds and STAY there (no WMF snap-back to 0).
        QVERIFY(sync({videoRow}));
        QCOMPARE(title->text(), "demo-mp4");
        QVERIFY(!panel->isLive());
        QTRY_VERIFY_WITH_TIMEOUT(player->playbackState() == QMediaPlayer::PlayingState
            && player->position() >= savedPos - 1500, 8000);
        QTest::qWait(500);
        const qint64 resumedPos = player->position();
        qInfo() << "Verified MP4 resume: beforeAlarmMs=" << savedPos << "afterRecoveryMs=" << resumedPos;
        QVERIFY2(resumedPos >= savedPos - 1500 && resumedPos <= savedPos + 5000,
            qPrintable(QString("Resumed at unexpected position %1 (saved %2)").arg(resumedPos).arg(savedPos)));

        // 4. Withdrawing the video clears its saved bookmark, so republishing starts from 0.
        QVERIFY(sync({}));
        QVERIFY(sync({videoRow}));
        QTRY_VERIFY_WITH_TIMEOUT(player->playbackState() == QMediaPlayer::PlayingState
            && player->duration() >= 35000, 8000);
        QTest::qWait(300);
        QVERIFY2(player->position() < 5000,
            qPrintable(QString("Expected fresh start <5000ms after withdraw, got %1").arg(player->position())));
    }
};

QTEST_MAIN(DisplayPriorityTest)
#include "display_priority.moc"
