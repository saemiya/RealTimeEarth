const http = require("http");
const fs   = require("fs");
const path = require("path");
const PORT = 9091;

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

var server = http.createServer(function (req, res) {
    var urlPath = req.url.split("?")[0];
    var filePath = path.join(__dirname, urlPath === "/" ? "index_parse.html" : urlPath);
    filePath = path.normalize(filePath);
    if (!filePath.startsWith(__dirname)) { res.writeHead(403); res.end("403"); return; }

    var ext = path.extname(filePath);
    var ct = MIME[ext] || "application/octet-stream";
    // JS/HTML 不缓存，开发阶段确保加载最新版本
    var cacheCtrl = (ext === ".js" || ext === ".html")
        ? "no-cache, no-store, must-revalidate"
        : "public, max-age=3600";

    try {
        if (fs.statSync(filePath).isDirectory()) filePath = path.join(filePath, "index.html");
        var data = fs.readFileSync(filePath);
        res.writeHead(200, {
            "Content-Type": ct,
            "Access-Control-Allow-Origin": "*",
            "Access-Control-Allow-Methods": "GET",
            "Cache-Control": cacheCtrl,
        });
        res.end(data);
    } catch (e) {
        res.writeHead(404);
        res.end("404 Not Found");
    }
});

server.listen(PORT, function () {
    console.log("[Cesium-Parse] http://127.0.0.1:" + PORT);
});
