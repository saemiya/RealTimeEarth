"use strict";

const fs = require("fs");
const path = require("path");

const dataDir = path.resolve(__dirname, "../data");
const binaryPath = path.join(dataDir, "radiation_sources_desc.bin");
const manifestPath = path.join(dataDir, "radiation_sources_manifest.json");
const MAX_POINTS = 80000;

function metadata() {
    const manifest = JSON.parse(fs.readFileSync(manifestPath, "utf8"));
    let cursor = 0;
    const validSources = Array.isArray(manifest.sources) && manifest.sources.length === 32 &&
        manifest.sources.every((source, index) => {
            if (source.id !== index + 1 || source.startRecord !== cursor ||
                !Number.isInteger(source.count) || source.count < 12 || source.count > 30) return false;
            cursor += source.count;
            return true;
        });
    if (manifest.recordSize !== 348 || manifest.sourceCount !== 32 || !validSources ||
        cursor !== manifest.totalRecords ||
        fs.statSync(binaryPath).size !== manifest.totalRecords * manifest.recordSize) {
        throw new Error("辐射源数据文件与清单不匹配，请重新运行生成器");
    }
    return { ...manifest, pointRecordSize: 21 };
}

function parseBounds(query) {
    const names = ["west", "south", "east", "north"];
    const values = names.map(name => query.has(name) ? Number(query.get(name)) : NaN);
    if (values.every(Number.isNaN)) return [-180, -90, 180, 90];
    if (values.some(value => !Number.isFinite(value))) throw new Error("视野坐标必须是有限数字");
    const [west, south, east, north] = values;
    if (west < -180 || east > 180 || south < -90 || north > 90 ||
        west >= east || south >= north) throw new Error("视野坐标范围无效");
    return values;
}

function points(query) {
    const manifest = metadata();
    const [west, south, east, north] = parseBounds(query);
    const requested = Number(query.get("maxPoints") || MAX_POINTS);
    const limit = Number.isFinite(requested) ? Math.max(1, Math.min(MAX_POINTS, Math.floor(requested))) : MAX_POINTS;
    const visible = manifest.sources.filter(source =>
        source.centerLon + source.lonRadius >= west && source.centerLon - source.lonRadius <= east &&
        source.centerLat + source.latRadius >= south && source.centerLat - source.latRadius <= north);
    // 21-byte transport: source, lon, lat, observation, firstInterceptTime, altitude.
    const result = Buffer.allocUnsafe(limit * 21);
    const record = Buffer.allocUnsafe(348);
    const fd = fs.openSync(binaryPath, "r");
    let written = 0;
    try {
        for (const source of visible) {
            const overlapLon = Math.max(0, Math.min(east, source.centerLon + source.lonRadius) - Math.max(west, source.centerLon - source.lonRadius));
            const overlapLat = Math.max(0, Math.min(north, source.centerLat + source.latRadius) - Math.max(south, source.centerLat - source.latRadius));
            const fraction = overlapLon * overlapLat / (4 * source.lonRadius * source.latRadius);
            const budget = Math.max(1, Math.floor(limit / visible.length));
            const stride = Math.max(1, Math.ceil(source.count * fraction / budget));
            for (let observation = 0; observation < source.count && written < limit; observation += stride) {
                const offset = (source.startRecord + observation) * 348;
                if (fs.readSync(fd, record, 0, 348, offset) !== 348) throw new Error("辐射源记录读取不完整");
                if (record.readUInt16BE(0) !== 0x55aa || record.readUInt16BE(346) !== 0xaa55 ||
                    record.readUInt16BE(2) !== source.id || record[284] !== 1) continue;
                const lon = record.readInt32BE(288);
                const lat = record.readInt32BE(292);
                if (lon < west * 1e6 || lon > east * 1e6 || lat < south * 1e6 || lat > north * 1e6) continue;
                const out = written++ * 21;
                result[out] = source.id;
                result.writeInt32LE(lon, out + 1);
                result.writeInt32LE(lat, out + 5);
                result.writeUInt32LE(record.readUInt32BE(4), out + 9);
                result.writeUInt32LE(record.readUInt32BE(8), out + 13);
                result.writeUInt32LE(record.readUInt32BE(296), out + 17);
            }
        }
    } finally {
        fs.closeSync(fd);
    }
    return result.subarray(0, written * 21);
}

function handle(req, res, requestUrl) {
    if (req.method !== "GET") return false;
    if (requestUrl.pathname !== "/api/radiation/meta" && requestUrl.pathname !== "/api/radiation/points") return false;
    try {
        const isMeta = requestUrl.pathname.endsWith("/meta");
        const body = isMeta ? Buffer.from(JSON.stringify(metadata())) : points(requestUrl.searchParams);
        res.writeHead(200, {
            "Content-Type": isMeta ? "application/json; charset=utf-8" : "application/octet-stream",
            "Content-Length": body.length,
            "Cache-Control": "no-store",
            "Access-Control-Allow-Origin": "*",
        });
        res.end(body);
    } catch (error) {
        const unavailable = error.code === "ENOENT";
        const body = JSON.stringify({ error: error.message });
        res.writeHead(unavailable ? 404 : 400, { "Content-Type": "application/json; charset=utf-8" });
        res.end(body);
    }
    return true;
}

module.exports = { handle, metadata, points };
