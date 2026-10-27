#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QWebEngineView>
#include <QJsonObject>
#include <QHash>
#include "HttpServer.h"
#include "WsServer.h"
#include "KeepTrackFetcher.h"

class ReplayDialog;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void onReplayClicked();
    void onFrontendMessage(const QJsonObject &msg);

private:
    void setupUi();
    void storeSatellite(const QJsonObject &sat);

    QWebEngineView *m_webView;
    HttpServer *m_httpServer;
    WsServer *m_wsServer;
    KeepTrackFetcher *m_keepTrackFetcher;
    ReplayDialog *m_replayDlg = nullptr;

        /// Satellite database: NORAD ID -> full JSON for frontend detail queries.
    QHash<int, QJsonObject> m_satelliteDb;
};

#endif // MAINWINDOW_H

