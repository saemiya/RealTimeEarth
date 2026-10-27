#ifndef CESIUMPARSEVIEW_H
#define CESIUMPARSEVIEW_H

#include <QWidget>

class QWebEngineView;

/**
 * Cesium 解析展示视图（单例）
 *
 * 内嵌 QWebEngineView，加载 http://127.0.0.1:9091 (index_parse.html)
 * 提供 runJavaScript() 接口调用 CesiumParse API
 */
class CesiumParseView : public QWidget
{
    Q_OBJECT

public:
    static CesiumParseView *instance();

    /// 执行 JS 代码（调用 window.CesiumParse.* API）
    void runJavaScript(const QString &js);

    /// 清除地球上所有实体
    void clearAll();

    /// 飞到指定坐标
    void flyTo(double lon, double lat, double alt = 500000);

private:
    explicit CesiumParseView(QWidget *parent = nullptr);
    ~CesiumParseView() override;
    CesiumParseView(const CesiumParseView &) = delete;
    CesiumParseView &operator=(const CesiumParseView &) = delete;

    QWebEngineView *m_webView = nullptr;
    static CesiumParseView *s_instance;
};

#endif // CESIUMPARSEVIEW_H
