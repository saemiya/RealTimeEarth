#ifndef REPLAYDIALOG_H
#define REPLAYDIALOG_H

#include <QDialog>
#include <QListWidget>
#include <QLabel>
#include <QSlider>
#include <QPushButton>
#include <QPoint>
#include "ReplayController.h"

class ReplayDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ReplayDialog(QWidget *parent = nullptr);
    ~ReplayDialog();

    void setOutputDir(const QString &dir);
    ReplayController *controller() const { return m_controller; }

signals:
    void replayStartRequested(const QString &filePath, int speed);
    void replayPauseRequested();
    void replayResumeRequested();
    void replayStopRequested();
    void replaySeekRequested(int percent);

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;

private slots:
    void onFileSelected(QListWidgetItem *item);
    void onStartClicked();
    void onPauseClicked();
    void onStopClicked();
    void onSpeedChanged(int value);

private:
    void setupUi();
    void updateButtonState(const QString &state);

    ReplayController *m_controller;
    QLabel *m_lblSelectedFile;
    QSlider *m_speedSlider;
    QLabel *m_lblSpeed;
    QListWidget *m_fileList;
    QPushButton *m_btnStart;
    QPushButton *m_btnPause;
    QPushButton *m_btnStop;

    QString m_selectedFilePath;
    bool m_isPlaying = false;
    bool m_isPaused = false;

    QPoint m_dragPos;
    bool m_dragging = false;
};

#endif // REPLAYDIALOG_H
