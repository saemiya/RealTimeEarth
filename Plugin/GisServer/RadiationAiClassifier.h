#ifndef RADIATION_AI_CLASSIFIER_H
#define RADIATION_AI_CLASSIFIER_H

#include "RadiationWorkflowTypes.h"
#include <QObject>
#include <QNetworkAccessManager>
#include <QJsonObject>
#include <functional>

/** Calls the configured chat API with aggregate data and validates ranked suggestions. */
class RadiationAiClassifier : public QObject {
public:
    using Callback = std::function<void(const RadiationAiResult &, const QString &)>;
    explicit RadiationAiClassifier(QObject *parent = nullptr);
    /** Classify one saved observation; no raw binary or pulse-level records leave Qt. */
    void classify(const QJsonObject &features, Callback callback);
private:
    QNetworkAccessManager m_network;
};

#endif
