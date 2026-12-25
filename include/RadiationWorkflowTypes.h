#ifndef RADIATION_WORKFLOW_TYPES_H
#define RADIATION_WORKFLOW_TYPES_H

#include "RealtimeGisMapTypes.h"
#include <QDateTime>
#include <QJsonArray>
#include <QString>
#include <QVector>

/** A bounded map sample retained from one RadiationSourceDesc record. */
struct RadiationMapSample {
    double lon = 0;
    double lat = 0;
    quint32 altitude = 0;
    quint32 observation = 0;
    quint32 toa = 0;
};

/** Min/max/mean across all valid records in one file group. */
struct RadiationSignalStatistics {
    double rfMinMhz = 0;
    double rfMaxMhz = 0;
    double rfMeanMhz = 0;
    double pwMinNs = 0;
    double pwMaxNs = 0;
    double pwMeanNs = 0;
    double priMinNs = 0;
    double priMaxNs = 0;
    double priMeanNs = 0;
};

/** A group exists only within one imported file; sourceId is not a global target ID. */
struct RadiationObservedGroup {
    qint64 observationId = 0;
    qint64 observationBatchId = 0;
    quint16 sourceId = 0;
    quint64 count = 0;
    quint64 located = 0;
    quint32 firstToa = 0;
    quint32 lastToa = 0;
    GisRadiationObservation metrics;
    RadiationSignalStatistics statistics;
    QVector<GisRadiationObservation> matchObservations;
    QVector<RadiationMapSample> samples;
    /** One-based physical record numbers; kept only in the active Qt import for paged raw reads. */
    QVector<quint64> recordNumbers;
    RadiationMapSample firstLocatedSample;
    RadiationMapSample lastLocatedSample;
    bool hasLocatedTimeEndpoints = false;
    double centerLon = 0;
    double centerLat = 0;
    bool hasCenter = false;
    GisRadiationMatch databaseCandidate;
    bool hasDatabaseCandidate = false;
    QString reviewCategory;
    int reviewRevision = 0;
    QString reviewer;
    QString reviewReason;
    QString reviewAt;
    qint64 targetId = 0;
    QString targetName;
    int matchedObservations = 0;
    int testedObservations = 0;
};

/** Import metadata, bounded map samples and an in-memory index of every valid file record. */
struct RadiationImportBatch {
    qint64 batchId = 0;
    bool reused = false;
    QString fileName;
    QString fileSha256;
    QString filePath;
    qint64 fileSize = 0;
    QDateTime fileLastModified;
    quint64 totalRecords = 0;
    quint64 invalidRecords = 0;
    QVector<RadiationObservedGroup> groups;
};

/** AI returns ranked suggestions; scores are model claims, never calibrated probabilities. */
struct RadiationAiCandidate {
    QString category;
    double score = 0;
    QString reason;
};

/** The AI response and exact model version are saved without replacing DB evidence. */
struct RadiationAiResult {
    QString model;
    QString explanation;
    QVector<RadiationAiCandidate> candidates;
};

/** Human decision is the authoritative classification for an observed group. */
struct RadiationReviewDecision {
    qint64 observationId = 0;
    QString category;
    QString reviewer;
    QString reason;
    int expectedRevision = 0;
};

/** A durable target may link to multiple observations from different imports. */
struct RadiationPriorityTarget {
    qint64 targetId = 0;
    qint64 observationId = 0;
    QString name;
    QString priority;
    QString notes;
    QString createdBy;
};

/** A checked edit to target metadata; the reviewed equipment type stays in review_decisions. */
struct RadiationPriorityTargetEdit {
    qint64 targetId = 0;
    QString fileSha256;
    QString name;
    QString priority;
    QString notes;
    QString editor;
    QString reason;
    QString expectedName;
    QString expectedPriority;
    QString expectedNotes;
};

/** Worker result is passed back to the Qt HTTP thread without sharing SQL connections. */
struct RadiationImportOutcome {
    RadiationImportBatch batch;
    QString error;
};

#endif
