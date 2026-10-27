#ifndef DATAPARSETOOL_H
#define DATAPARSETOOL_H

#include <QObject>
#include "LoadData.h"
class DataParseTool : public QObject
{
    Q_OBJECT
public:
    explicit DataParseTool(QObject *parent = nullptr);
public:
    static DataParseTool* instance();
    bool parseTransDataFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize);
    bool parseFullDataFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize);
    bool parseSpectrumFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize);
    bool parsePanoramaScanFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize);
    bool parseMidFrequencyFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize);
    bool parseInternalStateFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize);
    bool parseAssistiveFrame(const QByteArray &buffer, int offset, QByteArray &frame, int &frameSize);

signals:

private:
    DataParseTool(const DataParseTool&) = delete;
    DataParseTool& operator=(const DataParseTool&) = delete;
    static DataParseTool* m_instance;

};

#endif // DATAPARSETOOL_H
