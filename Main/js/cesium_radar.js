/**
 * cesium_radar.js — 辐射源定位展示（Cesium 8088 端口专用）
 *
 * 接收 POST /api/radiation 发来的经纬高 JSON，在地球上用蓝色系标注。
 * 不同辐射源使用不同深浅的蓝色。
 */

(function () {
    "use strict";

    var viewer = window.CesiumViewer;
    if (!viewer) {
        console.error("[cesium_radar] CesiumViewer not found");
        return;
    }

    // ── 蓝色系调色板（16 种蓝色，超出则循环） ──
    var BLUE_PALETTE = [
        Cesium.Color.fromCssColorString("#0D47A1"),  // 深蓝
        Cesium.Color.fromCssColorString("#1565C0"),
        Cesium.Color.fromCssColorString("#1976D2"),
        Cesium.Color.fromCssColorString("#1E88E5"),
        Cesium.Color.fromCssColorString("#2196F3"),
        Cesium.Color.fromCssColorString("#42A5F5"),
        Cesium.Color.fromCssColorString("#64B5F6"),
        Cesium.Color.fromCssColorString("#90CAF9"),
        Cesium.Color.fromCssColorString("#BBDEFB"),  // 浅蓝
        Cesium.Color.fromCssColorString("#0288D1"),
        Cesium.Color.fromCssColorString("#0277BD"),
        Cesium.Color.fromCssColorString("#01579B"),
        Cesium.Color.fromCssColorString("#00BCD4"),  // 青色蓝
        Cesium.Color.fromCssColorString("#0097A7"),
        Cesium.Color.fromCssColorString("#00838F"),
        Cesium.Color.fromCssColorString("#006064"),
    ];

    var currentEntities = [];

    // ── 清除所有标注 ──
    function clearAll() {
        currentEntities.forEach(function (e) { viewer.entities.remove(e); });
        currentEntities = [];
    }

    // ── 在地球上绘制辐射源点 ──
    function plotRadiationSources(points) {
        clearAll();

        if (!points || points.length === 0) {
            document.getElementById("info").textContent = "辐射源：无数据";
            return;
        }

        points.forEach(function (pt, idx) {
            var color = BLUE_PALETTE[idx % BLUE_PALETTE.length];

            // 将高度(m)转换为 Cesium 高度
            var position = Cesium.Cartesian3.fromDegrees(pt.lon, pt.lat, pt.alt);

            var entity = viewer.entities.add({
                position: position,
                point: {
                    pixelSize: 10,
                    color: color,
                    outlineColor: Cesium.Color.WHITE,
                    outlineWidth: 1,
                },
                label: {
                    text: "#" + (idx + 1),
                    font: "14px Microsoft YaHei",
                    fillColor: Cesium.Color.WHITE,
                    outlineColor: Cesium.Color.BLACK,
                    outlineWidth: 2,
                    style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                    verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                    pixelOffset: new Cesium.Cartesian2(0, -14),
                },
                description:
                    "<table>" +
                    "<tr><td>索引:</td><td>" + (idx + 1) + "</td></tr>" +
                    "<tr><td>经度:</td><td>" + pt.lon.toFixed(6) + "°</td></tr>" +
                    "<tr><td>纬度:</td><td>" + pt.lat.toFixed(6) + "°</td></tr>" +
                    "<tr><td>高度:</td><td>" + pt.alt.toFixed(1) + " m</td></tr>" +
                    (pt.valid ? "" : "<tr><td colspan='2' style='color:#f59e0b;'>定位无效</td></tr>") +
                    "</table>",
            });

            currentEntities.push(entity);
        });

        document.getElementById("info").textContent =
            "辐射源：" + points.length + " 个 | 蓝色深浅区分";

        // 飞行到第一个辐射源
        var first = points[0];
        viewer.camera.flyTo({
            destination: Cesium.Cartesian3.fromDegrees(first.lon, first.lat, Math.max(first.alt * 2, 50000)),
            duration: 2,
        });

        console.log("[cesium_radar] 已绘制 " + points.length + " 个辐射源");
    }

    // ── 轮询获取最新辐射源数据 ──
    function fetchLatest() {
        var xhr = new XMLHttpRequest();
        xhr.open("GET", "/api/radiation", true);
        xhr.onload = function () {
            if (xhr.status === 200) {
                try {
                    var data = JSON.parse(xhr.responseText);
                    if (data.points && data.points.length > 0) {
                        plotRadiationSources(data.points);
                    }
                } catch (e) {
                    console.error("[cesium_radar] JSON parse error:", e);
                }
            }
        };
        xhr.onerror = function () {
            console.warn("[cesium_radar] Poll failed, retrying...");
        };
        xhr.send();
    }

    // ── 每 2 秒轮询一次 ──
    setInterval(fetchLatest, 2000);

    // 页面加载后立即尝试获取数据
    fetchLatest();

    console.log("[cesium_radar] API 就绪，轮询中...");
})();
