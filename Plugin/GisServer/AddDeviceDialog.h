#ifndef ADDDEVICEDIALOG_H
#define ADDDEVICEDIALOG_H

#include <QWidget>
#include <QLineEdit>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QComboBox>
#include <QCheckBox>
#include <QJsonObject>
#include <QJsonArray>
#include <QEvent>
#include <QPoint>

class AddDeviceDialog : public QWidget
{
    Q_OBJECT
public:
    explicit AddDeviceDialog(QWidget *parent = nullptr);

    /// 返回与 TargetStructNew 一致的 JSON 结构，直接可广播到前端
    QJsonObject deviceData() const;

signals:
    void accepted();
    void rejected();

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;

private:
    void setupUi();

    // ── 基本信息 ──
    QSpinBox *m_idSpin;
    QLineEdit *m_typeEdit;
    QLineEdit *m_nameEdit;
    QLineEdit *m_countryEdit;
    QComboBox *m_jmCombo;
    QComboBox *m_devTypeCombo;

    // ── 位置 ──
    QComboBox *m_locValidCombo;
    QComboBox *m_locTypeCombo;
    QDoubleSpinBox *m_lngSpin;
    QDoubleSpinBox *m_latSpin;
    QDoubleSpinBox *m_altSpin;

    // ── 波束参数 ──
    QCheckBox *m_beamCheck;
    QDoubleSpinBox *m_azimuthSpin;
    QDoubleSpinBox *m_elevationSpin;
    QDoubleSpinBox *m_hbwSpin;
    QDoubleSpinBox *m_vbwSpin;
    QDoubleSpinBox *m_rangeSpin;
    QDoubleSpinBox *m_nearRangeSpin;
    QCheckBox *m_scanCheck;
    QDoubleSpinBox *m_scanStartSpin;
    QDoubleSpinBox *m_scanEndSpin;
    QDoubleSpinBox *m_scanSpeedSpin;

    // ── 辐射源测量 ──
    QDoubleSpinBox *m_azErrSpin;
    QDoubleSpinBox *m_elErrSpin;
    QDoubleSpinBox *m_ampErrSpin;
    QDoubleSpinBox *m_rfErrSpin;
    QDoubleSpinBox *m_priErrSpin;
    QDoubleSpinBox *m_pwErrSpin;
    QDoubleSpinBox *m_confSpin;
    QSpinBox *m_batchSpin;

    // 拖拽移动
    QPoint m_dragPos;
    bool m_dragging = false;
};

#endif
