#include "RadiationFileImporter.h"
#include "LoadData.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QRandomGenerator>
#include <QtEndian>
#include <algorithm>
#include <cmath>

namespace {
static_assert(sizeof(RadiationSourceDesc) == 348, "RadiationSourceDesc protocol layout changed");
constexpr int recordSize = 348;
constexpr int recordsPerChunk = 16384;
constexpr int samplesPerGroup = 3000;

quint16 u16(const char *p) { return qFromBigEndian<quint16>(reinterpret_cast<const uchar *>(p)); }
quint32 u32(const char *p) { return qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(p)); }
qint16 s16(const char *p) { return qint16(u16(p)); }
qint32 s32(const char *p) { return qint32(u32(p)); }

/** Convert the protocol's nominal values into the catalog's documented units. */
GisRadiationObservation observation(const char *p) {
    GisRadiationObservation value;
    value.rfMhz = u32(p + 36) / 10.0;
    value.pwNs = u32(p + 228);
    value.priNs = u32(p + 84);
    value.doaAzimuthDeg = s16(p + 280) / 10.0;
    value.hasElevation = true;
    value.doaElevationDeg = s16(p + 282) / 10.0;
    return value;
}

QJsonObject observationJson(const GisRadiationObservation &value) {
    return {{"rfMHz", value.rfMhz}, {"pwNs", double(value.pwNs)},
            {"priNs", double(value.priNs)}, {"priUs", value.priNs / 1000.0},
            {"doaAz", value.doaAzimuthDeg}, {"doaEl", value.doaElevationDeg}};
}

QJsonArray u32Array(const char *p, int offset, int count) {
    QJsonArray result;
    for (int i = 0; i < count; ++i) result.append(double(u32(p + offset + i * 4)));
    return result;
}

QJsonArray u8Array(const char *p, int offset, int count) {
    QJsonArray result;
    for (int i = 0; i < count; ++i) result.append(int(quint8(p[offset + i])));
    return result;
}

/** Decode protocol values without applying classification or replacing the original integer units. */
QJsonObject rawRecordJson(const char *p, quint64 recordNumber) {
    return {{"recordNumber", double(recordNumber)},
        {"header", QJsonObject{{"startCode", QString::fromLatin1("0x%1").arg(u16(p), 4, 16, QLatin1Char('0')).toUpper()},
            {"sourceIndex", int(u16(p + 2))}, {"batchNumber", double(u32(p + 4))},
            {"firstInterceptTime", double(u32(p + 8))}, {"latestInterceptTime", double(u32(p + 12))},
            {"processStartSecond", int(u16(p + 16))}, {"processStartMs", int(u16(p + 18))},
            {"processEndSecond", int(u16(p + 20))}, {"processEndMs", int(u16(p + 22))},
            {"interceptCount", double(u32(p + 24))}, {"signalPower", int(u16(p + 28))},
            {"sourceFlag", int(quint8(p[30]))}, {"targetType", int(quint8(p[31]))}}},
        {"rf", QJsonObject{{"type", int(quint8(p[32]))}, {"count", int(quint8(p[33]))},
            {"pulseCount", int(u16(p + 34))}, {"nominal", double(u32(p + 36))},
            {"upper", double(u32(p + 40))}, {"lower", double(u32(p + 44))},
            {"values", u32Array(p, 48, 8)}}},
        {"pri", QJsonObject{{"type", int(quint8(p[80]))}, {"count", int(quint8(p[81]))},
            {"pulseCount", int(u16(p + 82))}, {"nominal", double(u32(p + 84))},
            {"upper", double(u32(p + 88))}, {"lower", double(u32(p + 92))},
            {"values", u32Array(p, 96, 32)}}},
        {"pw", QJsonObject{{"type", int(quint8(p[224]))}, {"count", int(quint8(p[225]))},
            {"pulseCount", int(u16(p + 226))}, {"nominal", double(u32(p + 228))},
            {"upper", double(u32(p + 232))}, {"lower", double(u32(p + 236))},
            {"values", u32Array(p, 240, 8)}}},
        {"postPw", QJsonObject{{"reserved2", int(quint8(p[272]))}, {"reserved3", int(quint8(p[273]))},
            {"reserved4", u8Array(p, 274, 2)}, {"interceptPulseCount", double(u32(p + 276))}}},
        {"direction", QJsonObject{{"azimuth", int(s16(p + 280))}, {"elevation", int(s16(p + 282))}}},
        {"location", QJsonObject{{"valid", int(quint8(p[284]))}, {"type", int(quint8(p[285]))},
            {"reserved0", u8Array(p, 286, 2)},
            {"longitude", double(s32(p + 288))}, {"latitude", double(s32(p + 292))},
            {"altitude", double(u32(p + 296))}, {"error", u32Array(p, 300, 3)},
            {"reserved1", u8Array(p, 312, 4)}}},
        {"quality", QJsonObject{{"azimuthRmsError", double(u32(p + 316))},
            {"elevationRmsError", double(u32(p + 320))}, {"amplitudeRmsError", double(u32(p + 324))},
            {"rfRmsError", double(u32(p + 328))}, {"priRmsError", double(u32(p + 332))},
            {"pulseWidthRmsError", double(u32(p + 336))}, {"signalConfidence", double(u32(p + 340))}}},
        {"tail", QJsonObject{{"reserved5", u8Array(p, 344, 2)},
            {"endCode", QString::fromLatin1("0x%1").arg(u16(p + 346), 4, 16, QLatin1Char('0')).toUpper()}}},
        {"hex", QString::fromLatin1(QByteArray(p, recordSize).toHex(' '))}};
}
}

RadiationImportBatch RadiationFileImporter::parseFile(const QString &path, QString *error) {
    if (error) error->clear();
    RadiationImportBatch batch;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法读取辐射源文件：%1").arg(file.errorString());
        return batch;
    }
    if (file.size() == 0 || file.size() % recordSize) {
        if (error) *error = QStringLiteral("文件长度不是 348 字节记录的整数倍");
        return batch;
    }
    const QFileInfo sourceInfo(path);
    batch.fileName = sourceInfo.fileName();
    batch.filePath = sourceInfo.absoluteFilePath();
    batch.fileSize = file.size();
    batch.fileLastModified = sourceInfo.lastModified();
    batch.totalRecords = quint64(file.size() / recordSize);
    QHash<quint16, int> indexes;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    quint64 recordNumber = 0;
    while (!file.atEnd()) {
        const QByteArray block = file.read(recordSize * recordsPerChunk);
        if (block.isEmpty() || block.size() % recordSize) {
            if (error) *error = QStringLiteral("读取辐射源文件时发生截断");
            return RadiationImportBatch{};
        }
        hash.addData(block);
        for (int offset = 0; offset < block.size(); offset += recordSize) {
            ++recordNumber;
            const char *p = block.constData() + offset;
            const quint16 id = u16(p + 2);
            if (u16(p) != 0x55aa || u16(p + 346) != 0xaa55 || id == 0) {
                ++batch.invalidRecords;
                continue;
            }
            int index = indexes.value(id, -1);
            if (index < 0) {
                if (indexes.size() >= 64) { ++batch.invalidRecords; continue; }
                index = batch.groups.size();
                indexes.insert(id, index);
                RadiationObservedGroup group;
                group.sourceId = id;
                batch.groups.append(group);
            }
            RadiationObservedGroup &group = batch.groups[index];
            ++group.count;
            group.recordNumbers.append(recordNumber);
            const quint32 firstToa = u32(p + 8);
            if (group.count == 1 || firstToa < group.firstToa) group.firstToa = firstToa;
            group.lastToa = std::max(group.lastToa, u32(p + 12));
            const auto value = observation(p);
            if (group.count == 1) {
                group.metrics = value;
                group.statistics.rfMinMhz = group.statistics.rfMaxMhz = group.statistics.rfMeanMhz = value.rfMhz;
                group.statistics.pwMinNs = group.statistics.pwMaxNs = group.statistics.pwMeanNs = double(value.pwNs);
                group.statistics.priMinNs = group.statistics.priMaxNs = group.statistics.priMeanNs = double(value.priNs);
            } else {
                auto &stats = group.statistics;
                stats.rfMinMhz = std::min(stats.rfMinMhz, value.rfMhz);
                stats.rfMaxMhz = std::max(stats.rfMaxMhz, value.rfMhz);
                stats.rfMeanMhz += (value.rfMhz - stats.rfMeanMhz) / double(group.count);
                stats.pwMinNs = std::min(stats.pwMinNs, double(value.pwNs));
                stats.pwMaxNs = std::max(stats.pwMaxNs, double(value.pwNs));
                stats.pwMeanNs += (double(value.pwNs) - stats.pwMeanNs) / double(group.count);
                stats.priMinNs = std::min(stats.priMinNs, double(value.priNs));
                stats.priMaxNs = std::max(stats.priMaxNs, double(value.priNs));
                stats.priMeanNs += (double(value.priNs) - stats.priMeanNs) / double(group.count);
            }
            if (group.matchObservations.size() < 4) group.matchObservations.append(value);
            else { group.matchObservations[2] = group.matchObservations[3]; group.matchObservations[3] = value; }
            if (quint8(p[284]) != 1) continue;
            const double lon = s32(p + 288) / 1e6;
            const double lat = s32(p + 292) / 1e6;
            if (lon < -180 || lon > 180 || lat < -90 || lat > 90) continue;
            ++group.located;
            RadiationMapSample sample;
            sample.lon = lon; sample.lat = lat;
            sample.altitude = u32(p + 296);
            sample.observation = u32(p + 4);
            sample.toa = firstToa;
            // 保留真实的时间端点，随机抽样也必须覆盖整组移动轨迹。
            if (!group.hasLocatedTimeEndpoints || sample.toa < group.firstLocatedSample.toa)
                group.firstLocatedSample = sample;
            if (!group.hasLocatedTimeEndpoints || sample.toa > group.lastLocatedSample.toa)
                group.lastLocatedSample = sample;
            group.hasLocatedTimeEndpoints = true;
            const quint64 slot = group.located <= samplesPerGroup ? group.located - 1 :
                QRandomGenerator::global()->bounded(quint32(std::min<quint64>(group.located, UINT32_MAX)));
            if (slot < samplesPerGroup) {
                if (slot == quint64(group.samples.size())) group.samples.append(sample);
                else group.samples[int(slot)] = sample;
            }
        }
    }
    if (batch.groups.isEmpty()) {
        if (error) *error = QStringLiteral("文件没有有效的辐射源记录");
        return RadiationImportBatch{};
    }
    const QFileInfo completedInfo(path);
    if (completedInfo.size() != batch.fileSize ||
        completedInfo.lastModified() != batch.fileLastModified) {
        if (error) *error = QStringLiteral("辐射源文件在导入过程中发生变化，请重新读取");
        return RadiationImportBatch{};
    }
    batch.fileSha256 = QString::fromLatin1(hash.result().toHex());
    std::sort(batch.groups.begin(), batch.groups.end(), [](const RadiationObservedGroup &a, const RadiationObservedGroup &b) {
        return a.sourceId < b.sourceId;
    });
    const int perGroupLimit = std::max(1, 48000 / batch.groups.size());
    for (auto &group : batch.groups) {
        if (group.samples.size() > perGroupLimit) group.samples.resize(perGroupLimit);
        if (group.hasLocatedTimeEndpoints && !group.samples.isEmpty()) {
            group.samples[0] = group.firstLocatedSample;
            if (group.samples.size() > 1) group.samples[group.samples.size() - 1] = group.lastLocatedSample;
        }
        if (!group.samples.isEmpty()) {
            double east = 0, north = 0, latitude = 0;
            for (const auto &sample : group.samples) {
                const double radians = sample.lon * 3.14159265358979323846 / 180.0;
                east += std::sin(radians); north += std::cos(radians); latitude += sample.lat;
            }
            group.centerLon = std::atan2(east, north) * 180.0 / 3.14159265358979323846;
            group.centerLat = latitude / group.samples.size();
            group.hasCenter = true;
        }
    }
    return batch;
}

QJsonObject RadiationFileImporter::toJson(const RadiationImportBatch &batch) {
    QJsonArray groups;
    quint32 earliestToa = 0;
    quint32 latestToa = 0;
    bool hasTime = false;
    for (const auto &group : batch.groups) {
        // 时间轴使用整份文件的有效观测范围，而不是地图抽样点的时间范围。
        if (group.count) {
            if (!hasTime || group.firstToa < earliestToa) earliestToa = group.firstToa;
            latestToa = std::max(latestToa, std::max(group.firstToa, group.lastToa));
            hasTime = true;
        }
        QJsonArray samples;
        for (const auto &sample : group.samples)
            samples.append(QJsonObject{{"lon", sample.lon}, {"lat", sample.lat},
                                       {"altitude", int(sample.altitude)},
                                       {"observation", double(sample.observation)}, {"toa", double(sample.toa)}});
        QJsonObject item{{"id", int(group.sourceId)}, {"observationId", double(group.observationId)},
                         {"batchId", double(group.observationBatchId)},
                         {"reviewCategory", group.reviewCategory},
                         {"reviewRevision", group.reviewRevision},
                         {"reviewer", group.reviewer}, {"reviewReason", group.reviewReason},
                         {"reviewAt", group.reviewAt},
                         {"targetId", double(group.targetId)}, {"targetName", group.targetName},
                         {"count", double(group.count)}, {"located", double(group.located)},
                         {"firstToa", double(group.firstToa)}, {"lastToa", double(group.lastToa)},
                         {"metrics", observationJson(group.metrics)}, {"samples", samples},
                         {"classificationStatus", group.hasDatabaseCandidate ? "matched" : "unmatched"}};
        if (group.hasCenter) { item["centerLon"] = group.centerLon; item["centerLat"] = group.centerLat; }
        if (group.hasDatabaseCandidate) {
            const auto &candidate = group.databaseCandidate;
            item["matchedType"] = candidate.deviceCategory;
            item["classification"] = QJsonObject{{"matched", true}, {"profileId", candidate.feature.profileId},
                {"imageId", candidate.feature.imageId}, {"deviceNameZh", candidate.deviceNameZh},
                {"deviceCategory", candidate.deviceCategory}, {"featureOrigin", candidate.feature.featureOrigin},
                {"verified", candidate.feature.verified}, {"rankingScore", candidate.rankingScore},
                {"matchedObservations", group.matchedObservations}, {"testedObservations", group.testedObservations}};
        }
        groups.append(item);
    }
    return {{"status", "ok"}, {"batchId", double(batch.batchId)}, {"reused", batch.reused},
            {"fileName", batch.fileName},
            {"sha256", batch.fileSha256}, {"totalRecords", double(batch.totalRecords)},
            {"invalidRecords", double(batch.invalidRecords)},
            {"firstToa", double(earliestToa)}, {"lastToa", double(latestToa)}, {"groups", groups}};
}

QJsonObject RadiationFileImporter::rawPage(const RadiationImportBatch &batch, quint16 sourceId,
                                            int page, int pageSize, QString *error) {
    if (error) error->clear();
    if (page < 1 || pageSize < 1 || pageSize > 200) {
        if (error) *error = QStringLiteral("原始记录页码或每页条数无效");
        return {};
    }
    const auto group = std::find_if(batch.groups.cbegin(), batch.groups.cend(),
        [sourceId](const RadiationObservedGroup &item) { return item.sourceId == sourceId; });
    if (group == batch.groups.cend()) {
        if (error) *error = QStringLiteral("当前文件没有该辐射源组");
        return {};
    }
    const QFileInfo info(batch.filePath);
    if (!info.isFile() || info.size() != batch.fileSize ||
        info.lastModified() != batch.fileLastModified) {
        if (error) *error = QStringLiteral("原始文件已移动或更改，请重新读取文件");
        return {};
    }
    QFile file(batch.filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法打开原始文件：%1").arg(file.errorString());
        return {};
    }
    const quint64 total = quint64(group->recordNumbers.size());
    const quint64 pages = (total + quint64(pageSize) - 1) / quint64(pageSize);
    if (quint64(page) > pages) {
        if (error) *error = QStringLiteral("原始记录页码超出范围");
        return {};
    }
    const quint64 first = (quint64(page) - 1) * quint64(pageSize);
    const quint64 last = std::min(first + quint64(pageSize), total);
    QJsonArray records;
    for (quint64 i = first; i < last; ++i) {
        const quint64 number = group->recordNumbers.at(int(i));
        const qint64 offset = qint64((number - 1) * recordSize);
        if (!file.seek(offset)) {
            if (error) *error = QStringLiteral("原始记录定位失败");
            return {};
        }
        const QByteArray data = file.read(recordSize);
        if (data.size() != recordSize || u16(data.constData()) != 0x55aa ||
            u16(data.constData() + 346) != 0xaa55 || u16(data.constData() + 2) != sourceId) {
            if (error) *error = QStringLiteral("原始记录内容已变化，请重新读取文件");
            return {};
        }
        records.append(rawRecordJson(data.constData(), number));
    }
    return {{"sourceId", int(sourceId)}, {"page", page}, {"pageSize", pageSize},
            {"total", double(total)}, {"totalPages", double(pages)}, {"records", records}};
}
