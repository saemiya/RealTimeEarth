#ifndef TASKPANEL_H
#define TASKPANEL_H

#include <QWidget>
#include <QPushButton>



class TaskPanel : public QWidget
{
    Q_OBJECT
public:
    explicit TaskPanel(QWidget *parent = nullptr);

signals:
    void addDeviceClicked();
    void manageDevicesClicked();
    void clearAllClicked();
    void recordToggled(bool recording);
    void sigStartRecording();
    void sigStopRecording();
    void replayClicked();

private:
    void
    setupUi();
    QPushButton *m_btnAdd;
    QPushButton *m_btnMgr;
    QPushButton *m_btnClear;
    QPushButton *m_btnRecord;
    QPushButton *m_btnReplay;
    bool m_recording = false;
};

#endif
