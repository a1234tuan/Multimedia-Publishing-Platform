#include <QApplication>
#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ruoyi-notice-probe"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Read RuoYi notices with a display account token."));
    parser.addHelpOption();
    const QCommandLineOption once(QStringLiteral("once"), QStringLiteral("Exit after checking the response."));
    parser.addOption(once);
    parser.addPositionalArgument(QStringLiteral("server"), QStringLiteral("RuoYi server base URL."),
                                 QStringLiteral("[server]"));
    parser.process(app);

    const QStringList args = parser.positionalArguments();
    const QUrl baseUrl(args.value(0, QStringLiteral("http://127.0.0.1:8080")), QUrl::StrictMode);
    const QString host = baseUrl.host();
    const bool localHttp = baseUrl.scheme() == QStringLiteral("http")
        && (host == QStringLiteral("127.0.0.1") || host == QStringLiteral("::1")
            || host == QStringLiteral("localhost"));
    if (args.size() > 1 || !baseUrl.isValid() || host.isEmpty() || !baseUrl.userInfo().isEmpty()
        || baseUrl.hasQuery() || baseUrl.hasFragment()
        || (!localHttp && baseUrl.scheme() != QStringLiteral("https"))) {
        QTextStream(stderr) << "Use a valid HTTPS URL or a loopback HTTP URL.\n";
        return 2;
    }

    const QByteArray token = qgetenv("RUOYI_PROBE_TOKEN").trimmed();
    qunsetenv("RUOYI_PROBE_TOKEN");
    if (token.isEmpty() || token.contains('\n') || token.contains('\r')) {
        QTextStream(stderr) << "Set RUOYI_PROBE_TOKEN to a display account session token.\n";
        return 2;
    }

    QWidget window;
    window.setWindowTitle(QStringLiteral("若依公告 · 连接验证"));
    window.resize(500, 260);
    auto *layout = new QVBoxLayout(&window);
    auto *status = new QLabel(QStringLiteral("正在读取若依公告…"), &window);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    auto *noticeList = new QListWidget(&window);
    layout->addWidget(status);
    layout->addWidget(noticeList);
    const bool exitAfterResponse = parser.isSet(once);
    if (!exitAfterResponse) {
        window.show();
    }

    QNetworkAccessManager network;
    QUrl url = baseUrl;
    QString path = url.path();
    if (path.endsWith(u'/')) {
        path.chop(1);
    }
    url.setPath(path + QStringLiteral("/system/notice/listTop"));
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("Authorization", "Bearer " + token);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(8000);

    QNetworkReply *reply = network.get(request);
    QTimer::singleShot(10000, reply, [reply] { reply->abort(); });
    QObject::connect(reply, &QNetworkReply::finished, &app, [&, reply] {
        reply->deleteLater();
        const auto finish = [&](const QString &message, int exitCode) {
            status->setText(message);
            QTextStream(exitCode == 0 ? stdout : stderr) << message << Qt::endl;
            if (exitAfterResponse) {
                app.exit(exitCode);
            }
        };

        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || httpStatus != 200) {
            const QString error = httpStatus > 0
                ? QStringLiteral("HTTP %1").arg(httpStatus) : reply->errorString();
            finish(QStringLiteral("若依请求失败（%1）").arg(error), 1);
            return;
        }

        const QJsonDocument document = QJsonDocument::fromJson(reply->readAll());
        const QJsonObject envelope = document.object();
        const int code = envelope.value(QStringLiteral("code")).toInt(-1);
        const QJsonValue data = envelope.value(QStringLiteral("data"));
        if (!document.isObject() || code != 200 || !data.isArray()) {
            finish(QStringLiteral("若依返回无效或拒绝访问（业务码 %1）").arg(code), 1);
            return;
        }

        QStringList titles;
        for (const QJsonValue &notice : data.toArray()) {
            const auto title = notice.toObject().value(QStringLiteral("noticeTitle"));
            if (!title.isString() || title.toString().isEmpty()) {
                finish(QStringLiteral("若依公告缺少有效的 noticeTitle"), 1);
                return;
            }
            titles.append(title.toString());
        }
        noticeList->addItems(titles);
        finish(QStringLiteral("已读取 %1 条若依公告").arg(titles.size()), 0);
    });

    return app.exec();
}
