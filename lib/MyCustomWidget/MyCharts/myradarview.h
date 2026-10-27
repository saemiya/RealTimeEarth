#ifndef MYRADARVIEW_H
#define MYRADARVIEW_H

#include <QWidget>
#include <QVector>
#include <QPointF>
#include <QString>

class QTimer;

/*
 * 极坐标雷达展示（仅显示）：
 * - 同心距圈、方位线
 * - 扫描扇面
 * - 目标以红点绘制；坐标为方位角(°) + 归一化距离 [0,1]
 * - 可设置雷达圆盘直径；外圈显示方位角度数
 *
 * 约定：0° 为正北（屏幕向上），方位角顺时针增大；距离 0 在圆心，1 在最大半径处。
 */
class MyRadarView : public QWidget
{
    Q_OBJECT
public:
    explicit MyRadarView(QWidget *parent = nullptr);

    /** 雷达圆盘直径（像素），默认 200；外圈刻度与边距会在此基础上增加控件最小尺寸 */
    void setRadarDiameter(int diameterPixels);
    int radarDiameter() const { return m_radarDiameter; }

    /** 外圈方位数字与径向格线间隔（度），如 30 → 0°、30°…；常用 10、15、30、45 */
    void setAzimuthLabelStep(int degrees);
    int azimuthLabelStep() const { return m_azimuthLabelStepDeg; }

    /** 是否绘制外圈方位角度数字 */
    void setAzimuthLabelsVisible(bool on);
    bool azimuthLabelsVisible() const { return m_azimuthLabelsVisible; }

    void clearBlips();
    /** 添加目标：azimuthDegrees 方位角(°)，distance01 相对半径 0~1 */
    void addBlip(double azimuthDegrees, double distance01);
    /** 批量设置，每点 x=方位角(°)，y=距离[0,1] */
    void setBlips(const QVector<QPointF> &points);

    void setSweepEnabled(bool on);
    bool sweepEnabled() const { return m_sweepEnabled; }
    /** 扫描角速度，单位：度/秒 */
    void setSweepSpeed(double degreesPerSecond);
    double sweepSpeed() const { return m_sweepSpeedDps; }

    /** 扫描刷新间隔（毫秒），默认 33（约 30 FPS） */
    void setSweepIntervalMs(int ms);

    /** 最大量程文字（绘于下方），空则不画 */
    void setRangeLabel(const QString &text);
    QString rangeLabel() const { return m_rangeLabel; }

    QSize minimumSizeHint() const override;
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void onSweepTick();

private:
    /** 从圆心沿方位角方向，距离圆心 distance 像素的点 */
    QPointF pointOnRay(const QPointF &center, double distanceFromCenter,
                       double azimuthDeg) const;
    QPointF polarToScreen(const QPointF &center, double radiusPx,
                        double azimuthDeg, double distance01) const;
    void applyMinimumSizeFromRadar();

    void drawBackgroundDisk(QPainter &p, const QPointF &c, double r) const;
    void drawGrid(QPainter &p, const QPointF &c, double r) const;
    void drawAzimuthLabels(QPainter &p, const QPointF &c, double r) const;
    void drawSweep(QPainter &p, const QPointF &c, double r) const;
    void drawBlips(QPainter &p, const QPointF &c, double r) const;

    QTimer *m_timer = nullptr;
    double m_sweepAngleDeg = 0.0;
    double m_sweepSpeedDps = 120.0;
    bool m_sweepEnabled = true;
    QVector<QPointF> m_blips;
    QString m_rangeLabel;

    int m_radarDiameter = 200;
    int m_azimuthLabelStepDeg = 30;
    bool m_azimuthLabelsVisible = true;
    /** 圆盘边到外圈数字中心的额外距离（像素） */
    int m_labelRingDepth = 18;
    /** 量程文字区域高度（有文字时使用） */
    int m_rangeLabelReserve = 22;
};

#endif // MYRADARVIEW_H
