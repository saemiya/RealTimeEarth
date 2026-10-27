const http = require("http");
const fs   = require("fs");
const path = require("path");
const PORT = 8088;

const MIME = {
    ".html": "text/html; charset=utf-8",
    ".js":   "application/javascript",
    ".css":  "text/css",
    ".json": "application/json",
    ".png":  "image/png",  ".jpg": "image/jpeg", ".jpeg": "image/jpeg",
    ".gif":  "image/gif",  ".svg": "image/svg+xml",
    ".wasm": "application/wasm",
    ".glb":  "model/gltf-binary", ".gltf": "model/gltf+json",
    ".bin":  "application/octet-stream",
};

// 存储最新一批辐射源数据（供前端轮询或 SSE）
var latestRadarData = [];

var server = http.createServer(function (req, res) {
    // CORS
    res.setHeader("Access-Control-Allow-Origin", "*");
    res.setHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    res.setHeader("Access-Control-Allow-Headers", "Content-Type");

    if (req.method === "OPTIONS") {
        res.writeHead(204);
        res.end();
        return;
    }

    // ── POST /api/radiation → 接收辐射源 JSON ──
    if (req.method === "POST" && req.url === "/api/radiation") {
        var body = "";
        req.on("data", function (chunk) { body += chunk; });
        req.on("end", function () {
            try {
                var data = JSON.parse(body);
                latestRadarData = data.points || [];
                console.log("[Radar] POST received " + latestRadarData.length + " points");
                if (latestRadarData.length > 0) {
                    var p0 = latestRadarData[0];
                    console.log("[Radar]   First point: lon=" + p0.lon + " lat=" + p0.lat + " alt=" + p0.alt + " valid=" + p0.valid);
                }
                res.writeHead(200, { "Content-Type": "application/json" });
                res.end(JSON.stringify({ status: "ok", count: latestRadarData.length }));
            } catch (e) {
                console.error("[Radar] JSON parse error:", e.message);
                res.writeHead(400);
                res.end(JSON.stringify({ status: "error", message: e.message }));
            }
        });
        return;
    }

    // ── GET /api/radiation → 获取最新辐射源数据 ──
    if (req.method === "GET" && req.url === "/api/radiation") {
        console.log("[Radar] GET /api/radiation, returning " + latestRadarData.length + " points");
        res.writeHead(200, { "Content-Type": "application/json" });
        res.end(JSON.stringify({ points: latestRadarData }));
        return;
    }

    // ── 静态文件服务 ──
    var urlPath = req.url.split("?")[0];
    var filePath = path.join(__dirname, urlPath === "/" ? "index_radar.html" : urlPath);
    filePath = path.normalize(filePath);
    if (!filePath.startsWith(__dirname)) { res.writeHead(403); res.end("403"); return; }

    var ext = path.extname(filePath);
    var ct = MIME[ext] || "application/octet-stream";

    try {
        if (fs.statSync(filePath).isDirectory()) filePath = path.join(filePath, "index.html");
        var data = fs.readFileSync(filePath);
        res.writeHead(200, {
            "Content-Type": ct,
            "Access-Control-Allow-Origin": "*",
            "Cache-Control": "public, max-age=3600",
        });
        res.end(data);
    } catch (e) {
        res.writeHead(404);
        res.end("404 Not Found");
    }
});

server.listen(PORT, function () {
    console.log("[Radar] http://127.0.0.1:" + PORT);
});
