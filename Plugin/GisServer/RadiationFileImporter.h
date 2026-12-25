#ifndef RADIATION_FILE_IMPORTER_H
#define RADIATION_FILE_IMPORTER_H

#include "RadiationWorkflowTypes.h"
#include <QJsonObject>

/** Parses the packed, big-endian file in Qt; JavaScript receives display data only. */
class RadiationFileImporter {
public:
    /** Stream a local file, compute SHA-256, retain map samples and index valid record numbers. */
    static RadiationImportBatch parseFile(const QString &path, QString *error);
    /** Serialize an already classified batch for the view. */
    static QJsonObject toJson(const RadiationImportBatch &batch);
    /** Read one bounded page of complete RadiationSourceDesc records from the imported local file. */
    static QJsonObject rawPage(const RadiationImportBatch &batch, quint16 sourceId,
                               int page, int pageSize, QString *error);
};

#endif
