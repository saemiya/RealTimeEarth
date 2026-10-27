/**
 * cesium_parse.js — 数据解析展示（Cesium 9091 端口专用）
 * 
 * 接收外部调用，在地球上展示解析后的业务数据（全脉冲/数传/频谱等）
 */

(function () {
    "use strict";

    var viewer = window.CesiumViewer;
    if (!viewer) {
        console.error("[cesium_parse] CesiumViewer not found");
        return;
    }

    // ── 实体集合（按类型分组） ──
    var entities = {
        fullPulse:    [],  // 全脉冲
        transData:    [],  // 数传
        spectrum:     [],  // 频谱
        radiation:    [],  // 辐射源
        midFreq:      [],  // 中频
        interStatus:  [],  // 内部状态
        assistive:    [],  // 辅助数据
    };

    // ── 清除所有实体 ──
    function clearAll() {
        for (var key in entities) {
            entities[key].forEach(function (e) { viewer.entities.remove(e); });
            entities[key] = [];
        }
    }

    // ── 显示全脉冲数据 ──
    function showFullPulse(data) {
        clearAll();
        // TODO: 解析帧数据，提取经纬度，在地球上打点
        console.log("[cesium_parse] 展示全脉冲数据，帧数:", data ? data.length : 0);
    }

    // ── 显示数传数据 ──
    function showTransData(data) {
        clearAll();
        console.log("[cesium_parse] 展示数传数据");
    }

    // ── 显示频谱数据 ──
    function showSpectrum(data) {
        clearAll();
        console.log("[cesium_parse] 展示频谱数据");
    }

    // ── 蓝色系调色板 ──
    var BLUE_PALETTE = [
        Cesium.Color.fromCssColorString("#0D47A1"),
        Cesium.Color.fromCssColorString("#1565C0"),
        Cesium.Color.fromCssColorString("#1976D2"),
        Cesium.Color.fromCssColorString("#1E88E5"),
        Cesium.Color.fromCssColorString("#2196F3"),
        Cesium.Color.fromCssColorString("#42A5F5"),
        Cesium.Color.fromCssColorString("#64B5F6"),
        Cesium.Color.fromCssColorString("#90CAF9"),
        Cesium.Color.fromCssColorString("#BBDEFB"),
        Cesium.Color.fromCssColorString("#0288D1"),
        Cesium.Color.fromCssColorString("#0277BD"),
        Cesium.Color.fromCssColorString("#01579B"),
        Cesium.Color.fromCssColorString("#00BCD4"),
        Cesium.Color.fromCssColorString("#0097A7"),
        Cesium.Color.fromCssColorString("#00838F"),
        Cesium.Color.fromCssColorString("#006064"),
    ];

    // ── 在地球上绘制点 ──
    function plotPoints(points) {
        console.log("[cesium_parse] plotPoints 被调用, 数量=" + (points ? points.length : 0));
        if (!points || points.length === 0) {
            console.warn("[cesium_parse] plotPoints: 点数组为空，跳过绘制");
            return;
        }
        console.log("[cesium_parse] plotPoints: 首个点 lon=" + points[0].lon + " lat=" + points[0].lat + " alt=" + points[0].alt + " valid=" + points[0].valid);
        points.forEach(function (pt, idx) {
            var color = BLUE_PALETTE[idx % BLUE_PALETTE.length];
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
                    text: (pt.valid ? "" : "[!] ") + "#" + (idx + 1),
                    font: "12px Microsoft YaHei",
                    fillColor: pt.valid ? Cesium.Color.WHITE : Cesium.Color.YELLOW,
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
            entities.radiation.push(entity);
        });
        console.log("[cesium_parse] plotPoints: 已完成 " + points.length + " 个实体添加, viewer.entities 总数=" + viewer.entities.values.length);
        viewer.camera.flyTo({
            destination: Cesium.Cartesian3.fromDegrees(points[0].lon, points[0].lat, Math.max(points[0].alt * 2, 50000)),
            duration: 2,
        });
    }

    // ── 显示辐射源数据 ──
    function showRadiation(jsonStr) {
        console.log("[cesium_parse] showRadiation 被调用, 参数类型=" + typeof jsonStr);
        clearAll();
        try {
            var data = typeof jsonStr === "string" ? JSON.parse(jsonStr) : jsonStr;
            console.log("[cesium_parse] showRadiation: 解析后 data=" + JSON.stringify(data).substring(0, 200));
            var points = data.points || data;
            console.log("[cesium_parse] showRadiation: points 数量=" + (points ? points.length : "null/undefined"));
            if (points && points.length > 0) {
                plotPoints(points);
                console.log("[cesium_parse] 已绘制 " + points.length + " 个辐射源");
            } else {
                console.warn("[cesium_parse] 辐射源数据为空, data=" + JSON.stringify(data));
            }
        } catch (e) {
            console.error("[cesium_parse] showRadiation 解析失败:", e.message, e.stack);
        }
    }

    // ── 显示中频数据 ──
    function showMidFreq(data) {
        clearAll();
        console.log("[cesium_parse] 展示中频数据");
    }

    // ── 显示内部状态数据 ──
    function showInterStatus(data) {
        clearAll();
        console.log("[cesium_parse] 展示内部状态数据");
    }

    // ── 显示辅助数据 ──
    function showAssistive(data) {
        clearAll();
        console.log("[cesium_parse] 展示辅助数据");
    }

    // ── 飞行到指定坐标 ──
    function flyTo(lon, lat, alt) {
        viewer.camera.flyTo({
            destination: Cesium.Cartesian3.fromDegrees(lon, lat, alt || 500000),
            duration: 2,
        });
    }

    // ── 暴露 API 到全局 ──
    window.CesiumParse = {
        clearAll:       clearAll,
        showFullPulse:  showFullPulse,
        showTransData:  showTransData,
        showSpectrum:   showSpectrum,
        showRadiation:  showRadiation,
        showMidFreq:    showMidFreq,
        showInterStatus:showInterStatus,
        showAssistive:  showAssistive,
        flyTo:          flyTo,
    };

    // ── 轮询 8088 获取辐射源数据 ──
    var lastRadarCount = -1;
    var pollCount = 0;
    function pollRadarFrom8088() {
        pollCount++;
        var xhr = new XMLHttpRequest();
        xhr.open("GET", "http://127.0.0.1:8088/api/radiation", true);
        xhr.timeout = 5000;
        xhr.onload = function () {
            if (xhr.status === 200) {
                try {
                    var raw = xhr.responseText;
                    console.log("[cesium_parse] 轮询#" + pollCount + " 收到响应, 长度=" + raw.length + " 前200字符=" + raw.substring(0, 200));
                    var data = JSON.parse(raw);
                    console.log("[cesium_parse] 轮询#" + pollCount + " JSON解析成功, points=" + (data.points ? data.points.length : "undefined"));
                    if (data.points && data.points.length > 0) {
                        if (data.points.length !== lastRadarCount) {
                            console.log("[cesium_parse] 轮询#" + pollCount + " 检测到新数据! 上次=" + lastRadarCount + " 本次=" + data.points.length);
                            lastRadarCount = data.points.length;
                            showRadiation(data);
                        } else {
                            console.log("[cesium_parse] 轮询#" + pollCount + " 数据未变化, 跳过 (count=" + data.points.length + ")");
                        }
                    } else {
                        console.log("[cesium_parse] 轮询#" + pollCount + " points 为空或0");
                    }
                } catch (e) {
                    console.error("[cesium_parse] 轮询#" + pollCount + " JSON解析失败:", e.message);
                }
            } else {
                console.warn("[cesium_parse] 轮询#" + pollCount + " HTTP状态=" + xhr.status);
            }
        };
        xhr.onerror = function () {
            console.warn("[cesium_parse] 轮询#" + pollCount + " 网络错误 (8088 未就绪?)");
        };
        xhr.ontimeout = function () {
            console.warn("[cesium_parse] 轮询#" + pollCount + " 超时");
        };
        xhr.send();
    }
    setInterval(pollRadarFrom8088, 2000);
    console.log("[cesium_parse] 启动辐射源轮询 (8088, 间隔2s)");
    pollRadarFrom8088();

    console.log("[cesium_parse] API 就绪: CesiumParse（辐射源轮询 8088）");
})();
