#include "MainWindow.h"
#include "SocketManagerNew.h"
#include "ReplayDialog.h"
#include "SatelliteStruct.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QStringList>
#include <QCoreApplication>
#include <QWebEngineSettings>
#include <QSplitter>
#include <QPalette>

#ifdef _MSC_VER
#define strnlen qstrnlen
#endif

// Parse SatelliteStruct binary data into JSON. A packet may contain multiple satellites.
static QJsonDocument parseSatelliteStructToJson(const QByteArray &data);

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_webView(nullptr),
      m_httpServer(nullptr),
      m_wsServer(nullptr),
      m_keepTrackFetcher(nullptr)
{
    setupUi();
    // Static HTTP server on port 9090.
    m_httpServer = new HttpServer(this);
    m_httpServer->setSatelliteDb(&m_satelliteDb);

    QString cesiumRoot = QDir::cleanPath(QString::fromLatin1(CESIUM_ROOT));
    QDir rootDir(cesiumRoot);
    auto hasIndexHtml = [](const QDir &dir)
    {
        return dir.exists() && dir.exists("index.html");
    };

    if (!hasIndexHtml(rootDir))
    {
        const QString appPath = QCoreApplication::applicationDirPath();
        const QString currentPath = QDir::currentPath();
        QStringList candidates;
        candidates << appPath
                   << QDir::cleanPath(appPath + "/..")
                   << QDir::cleanPath(appPath + "/../..")
                   << QDir::cleanPath(appPath + "/../../Main")
                   << QDir::cleanPath(appPath + "/../Main")
                   << currentPath
                   << QDir::cleanPath(currentPath + "/..")
                   << QDir::cleanPath(currentPath + "/../..")
                   << QDir::cleanPath(currentPath + "/../../Main");

        for (const QString &candidate : candidates)
        {
            QDir direct(candidate);
            if (hasIndexHtml(direct))
            {
                rootDir = direct;
                break;
            }

            QDir mainChild(QDir(candidate).filePath("Main"));
            if (hasIndexHtml(mainChild))
            {
                rootDir = mainChild;
                break;
            }
        }
    }

    if (!hasIndexHtml(rootDir))
    {
        qCritical() << "[HTTP] Cannot locate Cesium index.html, root candidate:" << rootDir.absolutePath();
    }
    m_httpServer->setStaticRootDir(rootDir.absolutePath());

    QString ommPath;
    QStringList ommCandidates;
    ommCandidates << QDir(QCoreApplication::applicationDirPath()).filePath("catalog.omm")
                  << QDir(QCoreApplication::applicationDirPath()).filePath("../catalog.omm")
                  << QDir(QCoreApplication::applicationDirPath()).filePath("../../Plugin/GisServer/catalog.omm")
                  << QDir(rootDir.absolutePath()).filePath("../Plugin/GisServer/catalog.omm")
                  << QDir(QDir::currentPath()).filePath("catalog.omm");
    for (const QString &candidate : ommCandidates)
    {
        const QString clean = QDir::cleanPath(candidate);
        if (QFileInfo::exists(clean))
        {
            ommPath = clean;
            break;
        }
    }
    if (!ommPath.isEmpty())
    {
        m_httpServer->setOmmFilePath(ommPath);
    }
    m_httpServer->start(9090);
    // WebSocket server on port 8081.
    m_wsServer = new WsServer(8081, this);
    m_wsServer->setCatalogData(m_httpServer->ommCache());
    connect(m_wsServer, &WsServer::messageReceived, this, &MainWindow::onFrontendMessage);
    // KeepTrack realtime fetcher and batched push pipeline.
    m_keepTrackFetcher = new KeepTrackFetcher(this);
    m_keepTrackFetcher->setSatelliteDb(&m_satelliteDb);
    connect(m_httpServer, &HttpServer::keepTrackFetchRequested,
            m_keepTrackFetcher, &KeepTrackFetcher::startFetch);
    connect(m_keepTrackFetcher, &KeepTrackFetcher::batchReady, this,
            [this](const QJsonObject &msg)
            {
                m_wsServer->broadcast(QJsonDocument(msg).toJson(QJsonDocument::Compact));
            });
    connect(m_keepTrackFetcher, &KeepTrackFetcher::statusChanged, this,
            [this](const QJsonObject &msg)
            {
                m_wsServer->broadcast(QJsonDocument(msg).toJson(QJsonDocument::Compact));
            });
    connect(m_keepTrackFetcher, &KeepTrackFetcher::finished, this,
            [](const QJsonObject &summary)
            {
                qDebug() << "[KeepTrack] finished" << summary.value("total").toInt();
            });
    connect(m_keepTrackFetcher, &KeepTrackFetcher::failed, this,
            [](const QString &message)
            {
                qWarning() << "[KeepTrack]" << message;
            });

    // SocketManager UDP input.
    auto *sockMgr = SocketManager::instance();
    sockMgr->startUdp(60003);
    // Parse UDP SatelliteStruct data and push it to WebSocket.
    connect(sockMgr, &SocketManager::sigUdpDataReceived, this,
            [this, sockMgr](quint16 port, QString ip, quint16 senderPort, QByteArray data)
            {
                if (sockMgr->isUdpPaused(port))
                    return;

                const int dataSize = data.size();
                qDebug() << "[UDP:" << port << "] from" << ip << ":" << senderPort
                         << "size:" << dataSize << "bytes";

                QJsonDocument doc = parseSatelliteStructToJson(data);
                if (!doc.isNull())
                {
                    QByteArray json = doc.toJson(QJsonDocument::Compact);
                    m_wsServer->broadcast(json);
                    // Cache full satellite records for frontend detail queries.
                    QJsonObject obj = doc.object();
                    QJsonArray targets = obj["targets"].toArray();
                    for (const QJsonValue &val : targets)
                    {
                        QJsonObject sat = val.toObject();
                        int id = sat.value("id").toInt(sat.value("noradId").toInt());
                        if (id > 0)
                        {
                            m_satelliteDb.insert(id, sat);
                        }
                    }
                }
            });

    m_webView->load(QUrl("http://127.0.0.1:9090"));
}

MainWindow::~MainWindow() {}

void MainWindow::setupUi()
{
    setWindowTitle(QString::fromUtf8(u8"卫星控制与 AI 助手"));
    resize(1280, 800);
    // Avoid white flash with a dark window background.
    setStyleSheet("QMainWindow{background:#0a0a10;}");

    QWidget *central = new QWidget(this);
    QVBoxLayout *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // WebEngine full screen display.
    m_webView = new QWebEngineView(this);
    m_webView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_webView->setAttribute(Qt::WA_OpaquePaintEvent, false);
    m_webView->setStyleSheet("background:#0a0a10;");
    QPalette pal = m_webView->palette();
    pal.setColor(QPalette::Window, QColor(10, 10, 16));
    m_webView->setPalette(pal);
    m_webView->setAutoFillBackground(true);

    QWebEngineSettings *s = m_webView->settings();
    s->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);
    s->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
    s->setAttribute(QWebEngineSettings::WebGLEnabled, true);
    s->setAttribute(QWebEngineSettings::LocalStorageEnabled, true);
    // Forward JavaScript console messages to Qt logs.
    class DebugWebPage : public QWebEnginePage
    {
    public:
        using QWebEnginePage::QWebEnginePage;

    protected:
        void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level, const QString &msg,
                                      int line, const QString &source) override
        {
            Q_UNUSED(source)
            if (level == ErrorMessageLevel)
                qWarning() << "[JS:" << line << "]" << msg;
            else
                qDebug() << "[JS:" << line << "]" << msg;
        }
    };
    m_webView->setPage(new DebugWebPage(this));

    rootLayout->addWidget(m_webView, 1);
    setCentralWidget(central);
}

// Replay controls.
void MainWindow::onReplayClicked()
{
    if (m_replayDlg)
    {
        qDebug() << "[Replay] replay dialog is already active";
        return;
    }

    auto *dlg = new ReplayDialog(this);
    dlg->setOutputDir(QCoreApplication::applicationDirPath() + "/recordings");
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    m_replayDlg = dlg;

    connect(dlg, &QObject::destroyed, this, [this]()
            { m_replayDlg = nullptr; });

    auto *sockMgr = SocketManager::instance();
    const quint16 kUdpPort = 60003;
    auto *ctrl = dlg->controller();

    connect(ctrl, &ReplayController::frameReady, this,
            [this](const QJsonDocument &doc, int /*frameIndex*/)
            {
                m_wsServer->broadcast(doc.toJson(QJsonDocument::Compact));
            });

    connect(ctrl, &ReplayController::progressChanged, this,
            [this](int percent, int current, int total)
            {
                QJsonObject prog;
                prog["action"] = "replayProgress";
                prog["percent"] = percent;
                prog["current"] = current;
                prog["total"] = total;
                m_wsServer->broadcast(QJsonDocument(prog).toJson(QJsonDocument::Compact));
            });

    connect(ctrl, &ReplayController::finished, this,
            [this, sockMgr, kUdpPort]()
            {
                sockMgr->resumeUdp(kUdpPort);
                m_replayDlg = nullptr;
                QJsonObject stopMsg;
                stopMsg["action"] = "replayStop";
                m_wsServer->broadcast(QJsonDocument(stopMsg).toJson(QJsonDocument::Compact));
                qDebug() << "[Replay] finished, UDP resumed";
            });

    connect(dlg, &ReplayDialog::replayStartRequested, this,
            [this, sockMgr, kUdpPort, ctrl, dlg](const QString & /*filePath*/, int speed)
            {
                QJsonObject clearMsg;
                clearMsg["action"] = "replayStart";
                clearMsg["speed"] = speed;
                m_wsServer->broadcast(QJsonDocument(clearMsg).toJson(QJsonDocument::Compact));

                sockMgr->pauseUdp(kUdpPort);
                ctrl->setSpeed(speed);
                ctrl->start();
                dlg->hide();
            });

    connect(dlg, &ReplayDialog::replayPauseRequested, this,
            [this]()
            {
                QJsonObject pauseMsg;
                pauseMsg["action"] = "replayPaused";
                m_wsServer->broadcast(QJsonDocument(pauseMsg).toJson(QJsonDocument::Compact));
            });

    connect(dlg, &ReplayDialog::replayResumeRequested, this,
            [this]()
            {
                QJsonObject resumeMsg;
                resumeMsg["action"] = "replayResumed";
                m_wsServer->broadcast(QJsonDocument(resumeMsg).toJson(QJsonDocument::Compact));
            });

    connect(dlg, &ReplayDialog::replayStopRequested, this,
            [this, sockMgr, kUdpPort]()
            {
                sockMgr->resumeUdp(kUdpPort);
                m_replayDlg = nullptr;
                QJsonObject stopMsg;
                stopMsg["action"] = "replayStop";
                m_wsServer->broadcast(QJsonDocument(stopMsg).toJson(QJsonDocument::Compact));
                qDebug() << "[Replay] stopped, UDP resumed";
            });

    dlg->show();
}

void MainWindow::onFrontendMessage(const QJsonObject &msg)
{
    const QString action = msg["action"].toString();
    if (action.isEmpty() || !m_replayDlg)
        return;

    auto *ctrl = m_replayDlg->controller();
    if (!ctrl)
        return;

    if (action == "replayPause")
    {
        ctrl->pause();
        QJsonObject pauseMsg;
        pauseMsg["action"] = "replayPaused";
        m_wsServer->broadcast(QJsonDocument(pauseMsg).toJson(QJsonDocument::Compact));
    }
    else if (action == "replayResume")
    {
        ctrl->resume();
        QJsonObject resumeMsg;
        resumeMsg["action"] = "replayResumed";
        m_wsServer->broadcast(QJsonDocument(resumeMsg).toJson(QJsonDocument::Compact));
    }
    else if (action == "replayStop")
    {
        ctrl->stop();
        SocketManager::instance()->resumeUdp(60003);
        m_replayDlg->close();
        m_replayDlg = nullptr;
        QJsonObject stopMsg;
        stopMsg["action"] = "replayStop";
        m_wsServer->broadcast(QJsonDocument(stopMsg).toJson(QJsonDocument::Compact));
        qDebug() << "[Replay] frontend requested stop, UDP resumed";
    }
    else if (action == "replaySeek")
    {
        int percent = msg["percent"].toInt(0);
        ctrl->seekTo(percent);
    }
    else if (action == "replaySetSpeed")
    {
        int speed = msg["speed"].toInt(1);
        ctrl->setSpeed(speed);
        QJsonObject speedMsg;
        speedMsg["action"] = "replaySpeedChanged";
        speedMsg["speed"] = speed;
        m_wsServer->broadcast(QJsonDocument(speedMsg).toJson(QJsonDocument::Compact));
    }
}

// Parse SatelliteStruct binary data into JSON. A packet may contain multiple satellites.
static QJsonDocument parseSatelliteStructToJson(const QByteArray &data)
{
    const int structSize = static_cast<int>(sizeof(SatelliteStruct));
    int count = data.size() / structSize;
    int remainder = data.size() % structSize;

    if (count < 1)
        return QJsonDocument();

    qDebug() << "[parseSatStruct] sizeof=" << structSize
             << "dataSize=" << data.size() << "count=" << count << "rem=" << remainder;

    const auto *raw = reinterpret_cast<const SatelliteStruct *>(data.constData());

    QJsonArray targets;
    for (int i = 0; i < count; ++i)
    {
        const SatelliteStruct &s = raw[i];

        QJsonObject sat;
        sat["id"] = static_cast<int>(s.noradId);
        sat["noradId"] = static_cast<int>(s.noradId);
        sat["cosparYear"] = static_cast<int>(s.cosparYear);
        sat["cosparLaunchNo"] = static_cast<int>(s.cosparLaunchNo);
        sat["cosparPart"] = QString(QChar(s.cosparPart));
        sat["alias"] = QString::fromUtf8(s.alias, strnlen(s.alias, 31));
        sat["source"] = static_cast<int>(s.source);
        sat["confidence"] = static_cast<int>(s.confidence);

        sat["deviceType"] = 2;
        sat["objectType"] = static_cast<int>(s.objectType);
        sat["countryCode"] = static_cast<int>(s.countryCode);
        sat["missionStatus"] = static_cast<int>(s.missionStatus);

        sat["semiMajorAxis"] = s.semiMajorAxis / 1000.0;
        sat["eccentricity"] = s.eccentricity / 1e9;
        sat["inclination"] = s.inclination / 1000.0;
        sat["raan"] = s.raan / 1000.0;
        sat["argPerigee"] = s.argPerigee / 1000.0;
        sat["meanAnomaly"] = s.meanAnomaly / 1000.0;
        sat["epochTime"] = static_cast<double>(s.epochTime);
        sat["perigeeAlt"] = s.perigeeAlt / 1000.0;
        sat["apogeeAlt"] = s.apogeeAlt / 1000.0;
        sat["period"] = static_cast<int>(s.period);
        sat["velocity"] = s.velocity / 10.0;
        sat["orbitType"] = static_cast<int>(s.orbitType);
        sat["orbitAge"] = static_cast<int>(s.orbitAge);
        sat["orbitUncertainty"] = s.orbitUncertainty / 10.0;

        sat["lat"] = s.currentLat / 1e6;
        sat["lng"] = s.currentLng / 1e6;
        sat["alt"] = s.currentAlt / 1e3;

        sat["type"] = QString::fromUtf8(s.missionPurpose, strnlen(s.missionPurpose, 15));
        sat["missionOwner"] = QString::fromUtf8(s.missionOwner, strnlen(s.missionOwner, 23));
        sat["launchMass"] = static_cast<int>(s.launchMass);
        sat["dryMass"] = static_cast<int>(s.dryMass);
        sat["length"] = static_cast<int>(s.length);
        sat["diameter"] = static_cast<int>(s.diameter);
        sat["wingspan"] = static_cast<int>(s.wingspan);
        sat["payloadMass"] = static_cast<int>(s.payloadMass);
        sat["powerBudget"] = static_cast<int>(s.powerBudget);
        sat["designLife"] = static_cast<int>(s.designLife);
        sat["propulsionType"] = static_cast<int>(s.propulsionType);
        sat["attitudeControl"] = static_cast<int>(s.attitudeControl);

        sat["launchVehicle"] = QString::fromUtf8(s.launchVehicle, strnlen(s.launchVehicle, 23));
        sat["launchSiteId"] = static_cast<int>(s.launchSiteId);
        sat["radarCrossSection"] = s.radarCrossSection / 100.0;
        sat["opticalMagnitude"] = s.opticalMagnitude / 10.0;
        sat["spinRate"] = static_cast<int>(s.spinRate);

        sat["constellation"] = QString::fromUtf8(s.constellation, strnlen(s.constellation, 23));
        sat["constellationSlot"] = static_cast<int>(s.constellationSlot);
        sat["constellationRole"] = static_cast<int>(s.constellationRole);

        sat["createTime"] = static_cast<double>(s.createTime);
        sat["updateTime"] = static_cast<double>(s.updateTime);
        sat["dataReceiveTime"] = static_cast<double>(s.dataReceiveTime);

        targets.append(sat);
    }

    QJsonObject wrapper;
    wrapper["action"] = "targetUpdate";
    wrapper["count"] = count;
    wrapper["targets"] = targets;
    return QJsonDocument(wrapper);
}
