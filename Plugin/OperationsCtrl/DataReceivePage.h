#ifndef DATARECEIVEPAGE_H
#define DATARECEIVEPAGE_H

#include <QWidget>

class QTextEdit;
class QLineEdit;
class QPushButton;
class QLabel;
class QComboBox;

/**
 * 数据接收页面
 * 布局：上方 UDP/TCP 端口控制区，下方存写日志区
 */
class DataReceivePage : public QWidget
{
    Q_OBJECT

public:
    explicit DataReceivePage(QWidget *parent = nullptr);
    ~DataReceivePage() override;

private slots:
    // ── UDP ──
    void toggleUdp();
    // ── TCP Server ──
    void toggleTcpServer();
    // ── TCP Client ──
    void toggleTcpClient();

    // ── SocketManager 数据回调 ──
    void onUdpData(quint16 localPort, QString ip, quint16 port, QByteArray data);
    void onTcpServerData(quint16 port, QByteArray data);
    void onTcpClientData(const QString &serverIp, quint16 serverPort, QByteArray data);

private:
    void setupUi();
    void appendLog(const QString &msg);
    QString fileRsvDir() const;

    // ── UDP 控件 ──
    QLineEdit *m_udpPortEdit = nullptr;
    QPushButton *m_udpToggleBtn = nullptr;
    QLabel *m_udpStatus = nullptr;
    bool m_udpRunning = false;

    // ── TCP Server 控件 ──
    QLineEdit *m_tcpServerPortEdit = nullptr;
    QPushButton *m_tcpServerToggleBtn = nullptr;
    QLabel *m_tcpServerStatus = nullptr;
    bool m_tcpServerRunning = false;

    // ── TCP Client 控件 ──
    QLineEdit *m_tcpClientIpEdit = nullptr;
    QLineEdit *m_tcpClientPortEdit = nullptr;
    QPushButton *m_tcpClientToggleBtn = nullptr;
    QLabel *m_tcpClientStatus = nullptr;
    bool m_tcpClientRunning = false;

    // ── 日志区 ──
    QTextEdit *m_logView = nullptr;
};

#endif // DATARECEIVEPAGE_H
