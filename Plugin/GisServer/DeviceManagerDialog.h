#ifndef DEVICEMANAGERDIALOG_H
#define DEVICEMANAGERDIALOG_H

#include <QDialog>
#include <QTableWidget>
#include <QPushButton>
#include <QVector>
#include <QPoint>

struct DeviceInfo
{
    QString id;
    QString name;
    bool isSatellite;
    bool visible = true;
};

class DeviceManagerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit DeviceManagerDialog(QWidget *parent = nullptr);

    void addDevice(const DeviceInfo &info);
    void removeDevice(const QString &id);
    void clearAll();
    int deviceCount() const { return m_devices.size(); }

signals:
    void deviceRemoved(const QString &id);
    void deviceVisibilityChanged(const QString &id, bool visible);

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;

private:
    void setupUi();
    void refreshTable();

    QTableWidget *m_table;
    QVector<DeviceInfo> m_devices;

    // 拖拽
    QPoint m_dragPos;
    bool m_dragging = false;
};

#endif
