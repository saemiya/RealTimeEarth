const http = require("http");
const fs = require("fs");
const path = require("path");
const radiationData = require("./radiationData");

const PORT = 8080;

const MIME_TYPES = {
    ".html": "text/html; charset=utf-8",
    ".js": "application/javascript",
    ".css": "text/css",
    ".json": "application/json",
    ".png": "image/png",
    ".jpg": "image/jpeg",
    ".jpeg": "image/jpeg",
    ".webp": "image/webp",
    ".gif": "image/gif",
    ".svg": "image/svg+xml",
    ".wasm": "application/wasm",
    ".glb": "model/gltf-binary",
    ".gltf": "model/gltf+json",
    ".bin": "application/octet-stream",
    ".ico": "image/x-icon",
    ".xml": "application/xml",
};

// Cesium 静态资源：设置长缓存（这些文件体积大且不常变）
var CACHE_CONTROL_MAP = {
    "/node_modules/cesium/": "public, max-age=86400",       // Cesium 库 缓存 24h
};

var server = http.createServer(function (req, res) {
    if (radiationData.handle(req, res, new URL(req.url, "http://localhost"))) return;
    var urlPath = req.url.split("?")[0];  // 去掉 query string
    var filePath = path.join(__dirname, urlPath === "/" ? "index.html" : urlPath);

    // 安全：防止目录遍历攻击
    filePath = path.normalize(filePath);
    if (!filePath.startsWith(__dirname)) {
        res.writeHead(403);
        res.end("403 Forbidden");
        return;
    }

    var ext = path.extname(filePath);
    var contentType = MIME_TYPES[ext] || "application/octet-stream";

    // 检查文件是否存在（同步检查，简化逻辑）
    if (!fs.existsSync(filePath) || fs.statSync(filePath).isDirectory()) {
        // 如果请求的是目录，尝试 index.html
        if (fs.existsSync(filePath) && fs.statSync(filePath).isDirectory()) {
            filePath = path.join(filePath, "index.html");
            contentType = "text/html; charset=utf-8";
        } else {
            res.writeHead(404);
            res.end("404 Not Found");
            return;
        }
    }

    fs.readFile(filePath, function (err, data) {
        if (err) {
            res.writeHead(500);
            res.end("500 Internal Server Error");
            return;
        }

        var headers = {
            "Content-Type": contentType,
            "Access-Control-Allow-Origin": "*",       // 允许跨域（Worker 加载需要）
        };

        // 为 Cesium 静态资源设置缓存头
        for (var prefix in CACHE_CONTROL_MAP) {
            if (urlPath.indexOf(prefix) === 0) {
                headers["Cache-Control"] = CACHE_CONTROL_MAP[prefix];
                break;
            }
        }

        res.writeHead(200, headers);
        res.end(data);
    });
});

server.listen(PORT, function () {
    console.log("============================================");
    console.log("  Cesium WebGIS 服务已启动");
    console.log("  访问地址: http://localhost:" + PORT);
    console.log("  离线模式: " + (process.env.OFFLINE === "true" ? "是" : "请修改 js/mapConfig.js 中的 App.OFFLINE_MODE"));
    console.log("============================================");
});
