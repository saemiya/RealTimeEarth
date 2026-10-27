#include "CesiumParseView.h"

#include <QVBoxLayout>
#include <QWebEngineView>
#include <QWebEnginePage>
#include <QWebChannel>
#include <QDebug>
#include <QDateTime>

// Qt 5.12 中 javaScriptConsoleMessage 为 protected 信号，通过子类暴露
class ConsolePage : public QWebEnginePage
{
    Q_OBJECT
public:
    using QWebEnginePage::QWebEnginePage;
signals:
    void consoleMessage(JavaScriptConsoleMessageLevel level,
                        const QString &message, int lineNumber, const QString &sourceID);

protected:
    void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level,
                                  const QString &message, int lineNumber,
                                  const QString &sourceID) override
    {
        emit consoleMessage(level, message, lineNumber, sourceID);
    }
};

CesiumParseView *CesiumParseView::s_instance = nullptr;

CesiumParseView *CesiumParseView::instance()
{
    if (!s_instance)
        s_instance = new CesiumParseView();
    return s_instance;
}

CesiumParseView::CesiumParseView(QWidget *parent)
    : QWidget(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);

    m_webView = new QWebEngineView(this);
    auto *page = new ConsolePage(m_webView);
    m_webView->setPage(page);

    // 将 JS 控制台消息转发到 Qt 后端（qDebug）
    connect(page, &ConsolePage::consoleMessage,
            [](QWebEnginePage::JavaScriptConsoleMessageLevel level,
               const QString &message, int lineNumber, const QString &sourceID)
            {
                Q_UNUSED(sourceID)
                const char *levelStr = "LOG";
                switch (level)
                {
                case QWebEnginePage::InfoMessageLevel:
                    levelStr = "INFO";
                    break;
                case QWebEnginePage::WarningMessageLevel:
                    levelStr = "WARN";
                    break;
                case QWebEnginePage::ErrorMessageLevel:
                    levelStr = "ERROR";
                    break;
                default:
                    break;
                }
                qDebug().noquote()
                    << QString("[JS: %1 L%2] %3").arg(levelStr).arg(lineNumber).arg(message);
            });

    // URL 加时间戳参数绕过 QWebEngine 磁盘缓存
    QString url = QString("http://127.0.0.1:9091?_t=%1")
                      .arg(QDateTime::currentSecsSinceEpoch());
    m_webView->setUrl(QUrl(url));
    lay->addWidget(m_webView);

    setMinimumHeight(200);
    setStyleSheet("background:#0b1020;border:1px solid #1e293b;");
}

CesiumParseView::~CesiumParseView() {}

void CesiumParseView::runJavaScript(const QString &js)
{
    if (m_webView)
    {
        m_webView->page()->runJavaScript(js, [](const QVariant &result)
                                         { Q_UNUSED(result) });
    }
}

void CesiumParseView::clearAll()
{
    runJavaScript("CesiumParse.clearAll();");
}

void CesiumParseView::flyTo(double lon, double lat, double alt)
{
    runJavaScript(QString("CesiumParse.flyTo(%1,%2,%3);").arg(lon).arg(lat).arg(alt));
}

#include "CesiumParseView.moc"
