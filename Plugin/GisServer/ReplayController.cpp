#include "ReplayController.h"
#include "ProtoalStruct.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QDebug>

////   回访控制
// 前向声明
static QJsonDocument parseSingleFrame(const QByteArray &data);

ReplayController::ReplayController(QObject *parent)
    : QObject(parent)
{
    m_outputDir = QDir::currentPath() + "/recordings";

    m_timer = new QTimer(this);
    m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer, &QTimer::timeout, this, &ReplayController::onTick);
}

ReplayController::~ReplayController()
{
    stop();
}

// ── 扫描 recordings 目录 ──
void ReplayController::scanFiles()
{
    QDir dir(m_outputDir);
    if (!dir.exists())
    {
        qWarning() << "[Replay] 目录不存在:" << m_outputDir;
        emit fileList({});
        return;
    }

    QStringList filters;
    filters << "*.bin";
    QStringList files = dir.entryList(filters, QDir::Files, QDir::Time); // 按时间倒序

    QStringList fullPaths;
    for (const QString &f : files)
        fullPaths << dir.absoluteFilePath(f);

    qDebug() << "[Replay] 扫描到" << fullPaths.size() << "个回放文件";
    emit fileList(fullPaths);
}

// ── 加载文件 → 切分帧 ──
bool ReplayController::loadFile(const QString &filePath)
{
    stop(); // 先停止当前播放

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
    {
        qWarning() << "[Replay] 无法打开文件:" << filePath;
        emit stateChanged("error");
        return false;
    }

    QByteArray rawData = file.readAll();
    file.close();

    if (rawData.isEmpty())
    {
        qWarning() << "[Replay] 文件为空:" << filePath;
        emit stateChanged("error");
        return false;
    }

    m_currentFile = filePath;
    parseFrames(rawData);

    qDebug() << "[Replay] 加载完成:" << filePath
             << "大小:" << rawData.size() / (1024.0 * 1024.0) << "MB"
             << "帧数:" << m_totalFrames;

    emit fileLoaded(m_totalFrames);
    emit stateChanged("loaded");
    return true;
}

// ── 按 TargetStruct 切分原始数据为帧 ──
void ReplayController::parseFrames(const QByteArray &rawData)
{
    m_frames.clear();
    m_currentFrame = 0;
    m_totalFrames = 0;

    int frameSize = kPerFrameCount * kStructSize; // 每帧字节数（通常 3×184=552）
    int totalStructs = rawData.size() / kStructSize;
    int totalFrames = totalStructs / kPerFrameCount;
    int remainderStructs = totalStructs % kPerFrameCount;

    for (int i = 0; i < totalFrames; ++i)
    {
        int offset = i * frameSize;
        m_frames.append(rawData.mid(offset, frameSize));
    }

    // 剩余不足一帧的结构体：单独作为最后一帧
    if (remainderStructs > 0)
    {
        int offset = totalFrames * frameSize;
        m_frames.append(rawData.mid(offset, remainderStructs * kStructSize));
    }

    m_totalFrames = m_frames.size();
}

// ── 设置倍速 ──
void ReplayController::setSpeed(int speed)
{
    if (speed < 1)
        speed = 1;
    if (speed > 5)
        speed = 5;
    m_speed = speed;

    // 如果正在播放，更新定时器间隔
    if (m_playing && !m_paused)
        m_timer->setInterval(1000 / m_speed);
}

// ── 开始播放 ──
void ReplayController::start()
{
    if (m_totalFrames == 0)
    {
        qWarning() << "[Replay] 没有加载文件，无法播放";
        return;
    }

    if (m_playing && !m_paused)
        return; // 已在播放

    m_playing = true;
    m_paused = false;

    if (m_currentFrame >= m_totalFrames)
        m_currentFrame = 0; // 重头开始

    m_timer->start(1000 / m_speed);

    qDebug() << "[Replay] 开始播放 倍速:" << m_speed << "x"
             << "当前帧:" << m_currentFrame << "/" << m_totalFrames;
    emit stateChanged("playing");
}

// ── 暂停 ──
void ReplayController::pause()
{
    if (!m_playing || m_paused)
        return;

    m_paused = true;
    m_timer->stop();

    qDebug() << "[Replay] 暂停 帧:" << m_currentFrame << "/" << m_totalFrames;
    emit stateChanged("paused");
}

// ── 恢复 ──
void ReplayController::resume()
{
    if (!m_playing || !m_paused)
        return;

    m_paused = false;
    m_timer->start(1000 / m_speed);

    qDebug() << "[Replay] 恢复播放";
    emit stateChanged("playing");
}

// ── 停止 ──
void ReplayController::stop()
{
    m_timer->stop();
    m_playing = false;
    m_paused = false;
    m_currentFrame = 0;

    qDebug() << "[Replay] 停止";
    emit stateChanged("stopped");
}

// ── 跳转到指定百分比 ──
void ReplayController::seekTo(int percent)
{
    if (m_totalFrames == 0)
        return;

    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;

    int targetFrame = (percent * m_totalFrames) / 100;
    m_currentFrame = qBound(0, targetFrame, m_totalFrames - 1);

    // 发送进度更新
    emit progressChanged(percent, m_currentFrame, m_totalFrames);
    qDebug() << "[Replay] 跳转到:" << percent << "%"
             << "帧:" << m_currentFrame << "/" << m_totalFrames;
}

// ── 定时器 tick：输出当前帧 ──
void ReplayController::onTick()
{
    if (!m_playing || m_paused)
        return;

    if (m_currentFrame >= m_totalFrames)
    {
        // 播放完毕
        m_timer->stop();
        m_playing = false;
        qDebug() << "[Replay] 播放完成";
        emit progressChanged(100, m_totalFrames, m_totalFrames);
        emit finished();
        return;
    }

    // 解析当前帧为 JSON
    const QByteArray &frameData = m_frames.at(m_currentFrame);
    QJsonDocument doc = parseSingleFrame(frameData);

    if (!doc.isNull())
    {
        emit frameReady(doc, m_currentFrame);
    }

    // 发送进度
    int percent = (m_totalFrames > 1)
                      ? (m_currentFrame * 100) / (m_totalFrames - 1)
                      : 100;
    emit progressChanged(percent, m_currentFrame, m_totalFrames);

    ++m_currentFrame;
}

// ═══════════════════════════════════════════════════════════
//  静态辅助：解析单帧二进制 → JSON（复用 MainWindow 逻辑）
// ═══════════════════════════════════════════════════════════
static QJsonDocument parseSingleFrame(const QByteArray &data)
{
    const int structSize = static_cast<int>(sizeof(TargetStruct));
    int count = data.size() / structSize;
    int remainder = data.size() % structSize;

    if (count < 1 || remainder != 0)
        return QJsonDocument();

    QJsonArray arr;
    const auto *raw = reinterpret_cast<const TargetStruct *>(data.constData());
    for (int i = 0; i < count; ++i)
    {
        const TargetStruct &t = raw[i];
        QJsonObject obj;
        obj["id"] = t.id;
        obj["name"] = QString::fromUtf8(t.cTargetname, strnlen(t.cTargetname, 19));
        obj["typeIdx"] = t.type;
        obj["type"] = QString::fromUtf8(t.cType, strnlen(t.cType, 19));
        obj["country"] = QString::fromUtf8(t.cCountry, strnlen(t.cCountry, 19));
        obj["jm"] = t.cJM;
        obj["lat"] = t.dlat;
        obj["lng"] = t.dlng;
        obj["alt"] = t.dalt;
        obj["heading"] = t.dheading;
        obj["pitch"] = t.dpitch;
        obj["roll"] = t.droll;
        obj["speed"] = t.dspeed;
        obj["time"] = static_cast<double>(t.lltime);
        if (t.type == TARGET_SATELLITE)
        {
            QJsonObject kp;
            kp["semiMajor"] = t.dsemi_major;
            kp["eccentricity"] = t.deccentricity;
            kp["inclination"] = t.dinclination;
            kp["raan"] = t.draan;
            kp["argPerigee"] = t.darg_perigee;
            kp["meanAnomaly"] = t.dmeanAnomaly;
            obj["kepler"] = kp;
        }
        arr.append(obj);
    }

    QJsonObject wrapper;
    wrapper["action"] = "targetUpdate";
    wrapper["count"] = count;
    wrapper["targets"] = arr;
    return QJsonDocument(wrapper);
}
