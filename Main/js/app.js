/* ========================================
   app.js — 全局入口 + 标绘工具 + 地图交互工具

   职责：
     1. 右侧标绘抽屉（点/线/面/圆/标签）
     2. 地图交互工具（飞到此处/添加标记/测量距离/测量面积/复制坐标）
     3. 回放控制面板
     4. 鼠标经纬度实时显示
     5. Toast 消息提示

   依赖：mapConfig.js（App.viewer）
   产出：App.startPlot / App.startMapTool / App.clearAllPlots 等
   ======================================== */

var App = window.App || {};

(function () {

    // ============================================================
    //  地图交互工具（替代原右键菜单）
    // ============================================================
    App._mapToolMode = null;       // 当前激活的地图工具
    App._mapToolHandler = null;    // ScreenSpaceEventHandler

    // 测距状态
    var _measureStart  = null;
    var _measureLine   = null;
    var _measureLabel  = null;

    // 测面积状态
    var _areaPts    = [];
    var _areaPoly   = null;
    var _areaLabel  = null;
    var _areaLines  = null;
    var _areaMarkers = [];   // 测面积辅助点（完成后清除）

    /** 将 Cartesian3 数组提升指定米数（远离地心方向） */
    function raisePositions(cartesians, meters) {
        meters = meters || 10;
        return cartesians.map(function (c) {
            var g = Cesium.Cartographic.fromCartesian(c);
            g.height += meters;
            return Cesium.Cartographic.toCartesian(g);
        });
    }

    /** 将单个 Cartesian3 提升指定米数 */
    function raisePosition(cartesian, meters) {
        var g = Cesium.Cartographic.fromCartesian(cartesian);
        g.height += (meters || 10);
        return Cesium.Cartographic.toCartesian(g);
    }

    /**
     * 启动地图交互工具
     * @param {string} mode — "flyTo" | "addMarker" | "measure" | "measureArea" | "copyCoords"
     */
    App.startMapTool = function (mode) {
        if (App._mapToolMode === mode) { App._stopMapTool(); return; }
        App._stopMapTool();
        App._stopPlotting();
        App._mapToolMode = mode;

        var viewer = App.viewer;
        var canvas = viewer.scene.canvas;
        var handler = new Cesium.ScreenSpaceEventHandler(canvas);
        App._mapToolHandler = handler;

        var labelMap = {
            flyTo: "🎯 点击地图 — 飞到该位置",
            addMarker: "📍 点击地图 — 添加标记",
            measure: "📏 点击地图设置起点，移动鼠标测距，再次点击确定终点",
            measureArea: "📐 点击地图添加顶点，右键闭合完成测面积",
            copyCoords: "📋 点击地图 — 复制经纬度"
        };
        App.showToast(labelMap[mode] || mode, "info");
        canvas.style.cursor = "crosshair";

        // ── 通用：左键点击拾取坐标 ──
        handler.setInputAction(function (click) {
            var cartesian = pickPosition(viewer, click.position);
            if (!Cesium.defined(cartesian)) return;
            var carto = Cesium.Cartographic.fromCartesian(cartesian);
            var lng = Cesium.Math.toDegrees(carto.longitude);
            var lat = Cesium.Math.toDegrees(carto.latitude);

            switch (mode) {
                case "flyTo":
                    viewer.camera.flyTo({
                        destination: Cesium.Cartesian3.fromDegrees(lng, lat, 2000),
                        orientation: { heading: 0, pitch: Cesium.Math.toRadians(-45), roll: 0 },
                        duration: 2.0
                    });
                    App._stopMapTool();
                    App.showToast("🎯 已飞至 " + lng.toFixed(4) + ", " + lat.toFixed(4), "success");
                    break;

                case "addMarker":
                    var mk = viewer.entities.add({
                        position: Cesium.Cartesian3.fromDegrees(lng, lat),
                        eyeOffset: new Cesium.ConstantProperty(new Cesium.Cartesian3(0, 0, -100)),
                        disableDepthTestDistance: Number.POSITIVE_INFINITY,
                        point: { pixelSize: 12, color: Cesium.Color.fromCssColorString("#ff4444"),
                                 outlineColor: Cesium.Color.WHITE, outlineWidth: 2 },
                        label: { text: lng.toFixed(4) + ", " + lat.toFixed(4),
                                 font: "13px Microsoft YaHei", fillColor: Cesium.Color.WHITE,
                                 outlineColor: Cesium.Color.BLACK, outlineWidth: 2,
                                 style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                                 verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                                 pixelOffset: new Cesium.Cartesian2(0, -16),
                                 disableDepthTestDistance: Number.POSITIVE_INFINITY }
                    });
                    App.plotMgr.add({ type: "point", entity: mk, positions: [{lng: lng, lat: lat, alt: 0}], name: lng.toFixed(4) + ", " + lat.toFixed(4), style: { color: "#ff4444", pixelSize: 12 } });
                    App._stopMapTool();
                    App.showToast("📍 标记已添加", "success");
                    break;

                case "measure":
                    if (!_measureStart) {
                        // 第一次点击：设置起点
                        _measureStart = { lng: lng, lat: lat, cartesian: cartesian };
                        _measureLine = viewer.entities.add({
                            polyline: { positions: new Cesium.CallbackProperty(function () {
                                return raisePositions([_measureStart.cartesian, _measureStart.cartesian]);
                            }, false), width: 2, material: new Cesium.PolylineDashMaterialProperty({
                                color: Cesium.Color.YELLOW, dashLength: 16 }),
                                disableDepthTestDistance: Number.POSITIVE_INFINITY },
                            disableDepthTestDistance: Number.POSITIVE_INFINITY
                        });
                        _measureLabel = viewer.entities.add({
                            position: cartesian,
                            eyeOffset: new Cesium.ConstantProperty(new Cesium.Cartesian3(0, 0, -100)),
                            label: { text: "0 m", font: "14px bold Microsoft YaHei",
                                     fillColor: Cesium.Color.YELLOW, outlineColor: Cesium.Color.BLACK,
                                     outlineWidth: 3, style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                                     verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                                     pixelOffset: new Cesium.Cartesian2(0, -10),
                                     disableDepthTestDistance: Number.POSITIVE_INFINITY }
                        });
                    } else {
                        // 第二次点击：确认终点
                        var dist = Cesium.Cartesian3.distance(_measureStart.cartesian, cartesian);
                        var txt = dist < 1000 ? dist.toFixed(1) + " m" : (dist / 1000).toFixed(2) + " km";
                        // 移除临时线
                        viewer.entities.remove(_measureLine);
                        viewer.entities.remove(_measureLabel);
                        // 起点标记
                        var sPos = Cesium.Cartesian3.fromDegrees(_measureStart.lng, _measureStart.lat, 10);
                        var ePos = raisePosition(cartesian, 10);
                        var mLine = viewer.entities.add({
                            polyline: { positions: [sPos, ePos], width: 3, material: Cesium.Color.YELLOW,
                                        disableDepthTestDistance: Number.POSITIVE_INFINITY },
                            disableDepthTestDistance: Number.POSITIVE_INFINITY
                        });
                        App.plotMgr.add({ type: "measure", entity: mLine,
                            positions: [{lng: _measureStart.lng, lat: _measureStart.lat, alt: 10},
                                        {lng: lng, lat: lat, alt: 10}],
                            name: "距离: " + txt, style: { color: "#FFFF00", width: 3 } });
                        _measureStart = null; _measureLine = null; _measureLabel = null;
                        App._stopMapTool();
                        App.showToast("📏 距离: " + txt, "success");
                    }
                    break;

                case "measureArea":
                    _areaPts.push({ lng: lng, lat: lat, cartesian: cartesian });
                    // 顶点标记（完成后清除）
                    var marker = viewer.entities.add({
                        position: Cesium.Cartesian3.fromDegrees(lng, lat, 10),
                        point: { pixelSize: 8, color: Cesium.Color.YELLOW,
                                 disableDepthTestDistance: Number.POSITIVE_INFINITY }
                    });
                    _areaMarkers.push(marker);
                    // 更新临时多边形
                    if (_areaPoly) viewer.entities.remove(_areaPoly);
                    if (_areaLines) viewer.entities.remove(_areaLines);
                    if (_areaLabel) viewer.entities.remove(_areaLabel);
                    if (_areaPts.length >= 1) {
                        var h = raisePositions(_areaPts.map(function(p){ return p.cartesian; }), 10);
                        _areaPoly = viewer.entities.add({
                            polygon: { hierarchy: new Cesium.PolygonHierarchy(h),
                                       material: Cesium.Color.YELLOW.withAlpha(0.25), outline: false },
                            disableDepthTestDistance: Number.POSITIVE_INFINITY
                        });
                        _areaLines = viewer.entities.add({
                            polyline: { positions: h, width: 2,
                                        material: new Cesium.PolylineDashMaterialProperty({
                                            color: Cesium.Color.YELLOW, dashLength: 16 }),
                                        disableDepthTestDistance: Number.POSITIVE_INFINITY },
                            disableDepthTestDistance: Number.POSITIVE_INFINITY
                        });
                        var area = calcPolygonArea(_areaPts);
                        var areaTxt = area < 1e6 ? Math.round(area).toLocaleString() + " m²"
                                                 : (area / 1e6).toFixed(3) + " km²";
                        _areaLabel = viewer.entities.add({
                            position: cartesian,
                            eyeOffset: new Cesium.ConstantProperty(new Cesium.Cartesian3(0, 0, -100)),
                            label: { text: areaTxt, font: "14px bold Microsoft YaHei",
                                     fillColor: Cesium.Color.YELLOW, outlineColor: Cesium.Color.BLACK,
                                     outlineWidth: 3, style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                                     verticalOrigin: Cesium.VerticalOrigin.CENTER,
                                     disableDepthTestDistance: Number.POSITIVE_INFINITY }
                        });
                    }
                    break;

                case "copyCoords":
                    var txt = lng.toFixed(6) + ", " + lat.toFixed(6);
                    navigator.clipboard.writeText(txt).then(function () {
                        App.showToast("📋 已复制: " + txt, "success");
                    }).catch(function () {
                        var ta = document.createElement("textarea");
                        ta.value = txt; document.body.appendChild(ta);
                        ta.select(); document.execCommand("copy");
                        document.body.removeChild(ta);
                        App.showToast("📋 已复制: " + txt, "success");
                    });
                    App._stopMapTool();
                    break;
            }
        }, Cesium.ScreenSpaceEventType.LEFT_CLICK);

        // ── 测距：鼠标移动更新临时线 ──
        if (mode === "measure") {
            handler.setInputAction(function (move) {
                if (!_measureStart) return;
                var cart = pickPosition(viewer, move.endPosition);
                if (!Cesium.defined(cart)) return;
                _measureLine.polyline.positions = new Cesium.CallbackProperty(function () {
                    return raisePositions([_measureStart.cartesian, cart]);
                }, false);
                var dist = Cesium.Cartesian3.distance(_measureStart.cartesian, cart);
                var txt = dist < 1000 ? dist.toFixed(1) + " m" : (dist / 1000).toFixed(2) + " km";
                _measureLabel.position = raisePosition(cart);
                _measureLabel.label.text = txt;
            }, Cesium.ScreenSpaceEventType.MOUSE_MOVE);
        }

        // ── 测面积：右键闭合 ──
        if (mode === "measureArea") {
            handler.setInputAction(function () {
                if (_areaPts.length < 3) {
                    App.showToast("⚠ 至少需要 3 个顶点", "warn");
                    return;
                }
                var area = calcPolygonArea(_areaPts);
                var txt = area < 1e6 ? Math.round(area).toLocaleString() + " m²"
                                     : (area / 1e6).toFixed(3) + " km²";
                // 移除临时实体 + 辅助顶点
                if (_areaPoly) viewer.entities.remove(_areaPoly);
                if (_areaLines) viewer.entities.remove(_areaLines);
                if (_areaLabel) viewer.entities.remove(_areaLabel);
                _areaMarkers.forEach(function(m) { viewer.entities.remove(m); });
                _areaMarkers = [];
                // 锁定多边形
                var h = raisePositions(_areaPts.map(function(p){ return p.cartesian; }), 10);
                var areaPoly = viewer.entities.add({
                    polygon: { hierarchy: new Cesium.PolygonHierarchy(h),
                               material: Cesium.Color.YELLOW.withAlpha(0.15),
                               outline: true, outlineColor: Cesium.Color.YELLOW, outlineWidth: 2 },
                    disableDepthTestDistance: Number.POSITIVE_INFINITY
                });
                App.plotMgr.add({ type: "measureArea", entity: areaPoly,
                    positions: _areaPts.map(function(p){ return {lng: p.lng, lat: p.lat, alt: 10}; }),
                    name: "面积: " + txt, style: { color: "#FFFF00" } });
                _areaPts = []; _areaPoly = null; _areaLines = null; _areaLabel = null;
                App._stopMapTool();
                App.showToast("📐 面积: " + txt, "success");
            }, Cesium.ScreenSpaceEventType.RIGHT_CLICK);
        }
    };

    /** 停止地图工具 */
    App._stopMapTool = function () {
        App._mapToolMode = null;
        if (App.viewer && App.viewer.scene && App.viewer.scene.canvas) {
            App.viewer.scene.canvas.style.cursor = "default";
        }
        if (App._mapToolHandler) {
            App._mapToolHandler.destroy();
            App._mapToolHandler = null;
        }
        // 清理测距/测面积临时状态
        _measureStart = null;
        if (_measureLine && App.viewer) App.viewer.entities.remove(_measureLine);
        if (_measureLabel && App.viewer) App.viewer.entities.remove(_measureLabel);
        _measureLine = null; _measureLabel = null;
        // 清理面积临时实体
        if (_areaPoly && App.viewer) App.viewer.entities.remove(_areaPoly);
        if (_areaLines && App.viewer) App.viewer.entities.remove(_areaLines);
        if (_areaLabel && App.viewer) App.viewer.entities.remove(_areaLabel);
        _areaMarkers.forEach(function(m) { if (App.viewer) App.viewer.entities.remove(m); });
        _areaMarkers = [];
        _areaPts = []; _areaPoly = null; _areaLines = null; _areaLabel = null;
    };

    // ── 辅助：从屏幕坐标拾取地球位置 ──
    function pickPosition(viewer, screenPos) {
        var cartesian = viewer.scene.pickPosition(screenPos);
        if (!Cesium.defined(cartesian)) {
            cartesian = viewer.scene.camera.pickEllipsoid(screenPos, viewer.scene.globe.ellipsoid);
        }
        return cartesian;
    }

    // ── Shoelace 公式计算多边形面积（m²） ──
    function calcPolygonArea(points) {
        if (points.length < 3) return 0;
        var sum = 0;
        for (var i = 0; i < points.length; i++) {
            var j = (i + 1) % points.length;
            sum += points[i].lng * points[j].lat;
            sum -= points[j].lng * points[i].lat;
        }
        var areaDeg = Math.abs(sum) / 2;
        var avgLat = 0;
        for (var k = 0; k < points.length; k++) avgLat += points[k].lat;
        avgLat /= points.length;
        var cosLat = Math.cos(Cesium.Math.toRadians(avgLat));
        return areaDeg * 111320 * 111320 * cosLat;
    }

    // ============================================================
    //  鼠标经纬度实时显示（原 rightMenu.js 功能）
    // ============================================================
    (function initMouseCoords() {
        var timer = setInterval(function () {
            if (!App.viewer) return;
            clearInterval(timer);
            var canvas = App.viewer.scene.canvas;
            var el = document.getElementById("mouseCoords");
            if (!el) return;
            canvas.addEventListener("mousemove", function (e) {
                var rect = canvas.getBoundingClientRect();
                var x = e.clientX - rect.left;
                var y = e.clientY - rect.top;
                var cartesian = App.viewer.scene.globe.pick(
                    App.viewer.camera.getPickRay(new Cesium.Cartesian2(x, y)),
                    App.viewer.scene
                );
                if (Cesium.defined(cartesian)) {
                    var c = Cesium.Cartographic.fromCartesian(cartesian);
                    el.textContent = "经度: " + Cesium.Math.toDegrees(c.longitude).toFixed(6) +
                                     "°  纬度: " + Cesium.Math.toDegrees(c.latitude).toFixed(6) + "°";
                }
            });
        }, 50);
    })();

    // ============================================================
    //  清空所有标绘（测距线/测面积/标记）
    // ============================================================
    App.clearAllPlots = function () {
        if (!App.plotMgr || App.plotMgr.count() === 0) {
            App.showToast("没有可清空的标绘", "info");
            return;
        }
        var count = App.plotMgr.count();
        App.plotMgr.clearAll();
        App.showToast("🗑 标绘已清空 (" + count + " 项)", "success");
    };

    console.log("[App] WebGIS 前端初始化完成");

    // 设置星座构型更新时间为当前日期
    (function () {
        var now = new Date();
        var y = now.getFullYear();
        var m = ("0" + (now.getMonth() + 1)).slice(-2);
        var d = ("0" + now.getDate()).slice(-2);
        var el = document.getElementById("spUpdateTime");
        if (el) el.textContent = y + "-" + m + "-" + d;
    })();

    /**
     * 清空所有实体（回放开始时调用）
     */
    App.clearAllEntities = function () {
        // 取消进行中的轨道环分批操作
        App._orbitBatchCancel = true;
        if (App._orbitBatchTimer) { clearTimeout(App._orbitBatchTimer); App._orbitBatchTimer = null; }
        // 重置预创建标记（下次收到数据会重新预创建）
        App._orbitRingsPreCreated = false;
        // 清理合并轨道环 Primitive（第 1 层批量渲染）
        if (App._orbitPrimitives && App.viewer && App.viewer.scene) {
            var types = Object.keys(App._orbitPrimitives);
            for (var ti = 0; ti < types.length; ti++) {
                var prim = App._orbitPrimitives[types[ti]];
                if (prim && !prim.isDestroyed()) {
                    try { App.viewer.scene.primitives.remove(prim); } catch (e) {}
                }
            }
            App._orbitPrimitives = {};
        }
        // 清理预创建的轨道环实体引用（第 2 层：选中卫星的高分辨率轨道）
        if (App._satData) {
            var satIds = Object.keys(App._satData);
            for (var s = 0; s < satIds.length; s++) {
                var sd = App._satData[satIds[s]];
                if (sd && sd._orbitLine) { sd._orbitLine = null; }
            }
        }
        // 重置已升级卫星追踪
        App._upgradedSatelliteId = null;
        // 先清理所有波束 Primitive（在 targetEntities 被清空前）
        if (App.targetEntities) {
            var ids = Object.keys(App.targetEntities);
            for (var i = 0; i < ids.length; i++) {
                var rec = App.targetEntities[ids[i]];
                if (rec) {
                    if (rec._beamPrim && !rec._beamPrim.isDestroyed()) {
                        try { App.viewer.scene.primitives.remove(rec._beamPrim); } catch (e) {}
                    }
                    if (rec._beamListener) {
                        try { App.viewer.scene.preRender.removeEventListener(rec._beamListener); } catch (e) {}
                    }
                }
            }
            App.targetEntities = {};
        }
        if (App.viewer && App.viewer.entities) {
            App.viewer.entities.removeAll();
        }
        if (App.targetData) {
            App.targetData = {};
        }
        if (App.plotMgr) {
            App.plotMgr.clearAll();
        }
        console.log("[App] 所有实体已清空");
    };

    /**
     * 显示/隐藏回放控制面板
     */
    App.showReplayPanel = function (show, speed) {
        var panel = document.getElementById("replayPanel");
        if (panel) {
            panel.style.display = show ? "block" : "none";
        }
        if (show) {
            document.getElementById("rpSpeedLabel").textContent = "⚡ " + (speed || 1) + "x";
            document.getElementById("rpBtnPause").textContent = "⏸ 暂停";
            document.getElementById("rpFill").style.width = "0%";
            document.getElementById("rpThumb").style.left = "0%";
            document.getElementById("rpInfo").textContent = "0 / 0";
        }
    };

    App.updateReplayProgress = function (percent, current, total) {
        var fill = document.getElementById("rpFill");
        var thumb = document.getElementById("rpThumb");
        var info = document.getElementById("rpInfo");
        if (fill) fill.style.width = percent + "%";
        if (thumb) thumb.style.left = percent + "%";
        if (info) info.textContent = current + " / " + total;
    };

    App.setReplayPauseBtn = function (isPlaying) {
        var btn = document.getElementById("rpBtnPause");
        if (btn) btn.textContent = isPlaying ? "⏸ 暂停" : "▶ 继续";
    };

    App.replayPause = function () {
        var btn = document.getElementById("rpBtnPause");
        if (btn && btn.textContent.indexOf("暂停") >= 0) {
            App.sendToBackend({ action: "replayPause" });
        } else {
            App.sendToBackend({ action: "replayResume" });
        }
    };

    App.replayStop = function () {
        App.sendToBackend({ action: "replayStop" });
    };

    // ── 右侧抽屉切换 ──
    App._activeDrawer = null;
    App.toggleDrawer = function (name) {
        var drawer = document.getElementById("drawer" + name.charAt(0).toUpperCase() + name.slice(1));
        var btn = document.querySelector("#rightToolbar .rtb-btn[data-drawer='" + name + "']");
        if (!drawer) return;

        if (App._activeDrawer === name) {
            drawer.classList.remove("open");
            if (btn) btn.classList.remove("active");
            App._activeDrawer = null;
            App._stopMapTool();
            App._stopPlotting();
        } else {
            if (App._activeDrawer) {
                var prev = document.getElementById("drawer" + App._activeDrawer.charAt(0).toUpperCase() + App._activeDrawer.slice(1));
                if (prev) prev.classList.remove("open");
                var prevBtn = document.querySelector("#rightToolbar .rtb-btn[data-drawer='" + App._activeDrawer + "']");
                if (prevBtn) prevBtn.classList.remove("active");
            }
            drawer.classList.add("open");
            if (btn) btn.classList.add("active");
            App._activeDrawer = name;
            if (name === "milplot") {
                drawer.querySelector(".drawer-body").scrollTop = 0;
                App.renderMilPlotList();
            }
        }
    };

    // ── 标绘工具（点/折线/多边形/圆/标签） ──
    App._plotMode = null;
    App._plotPoints = [];
    App._plotHandler = null;
    App._plotIdCounter = 0;

    App.startPlot = function (mode) {
        if (App._plotMode === mode) { App._stopPlotting(); return; }
        App._stopMapTool();
        App._stopPlotting();
        App._plotMode = mode;
        App._plotPoints = [];
        App.showToast("✏️ " + (mode === "point" ? "点击地图添加点标记" :
            mode === "polyline" ? "点击地图绘制折线，右键结束" :
            mode === "polygon" ? "点击地图绘制多边形，右键闭合" :
            mode === "circle" ? "点击地图设置圆心，移动鼠标调半径" :
            "点击地图添加文字标签"), "info");

        var viewer = App.viewer;
        var handler = new Cesium.ScreenSpaceEventHandler(viewer.scene.canvas);
        App._plotHandler = handler;

        var tempPoints = [];
        var tempEntities = [];
        var activeShape = null;

        handler.setInputAction(function (click) {
            var cartesian = pickPosition(viewer, click.position);
            if (!Cesium.defined(cartesian)) return;

            var carto = Cesium.Cartographic.fromCartesian(cartesian);
            var lng = Cesium.Math.toDegrees(carto.longitude);
            var lat = Cesium.Math.toDegrees(carto.latitude);

            if (mode === "point") {
                var pm = viewer.entities.add({
                    position: cartesian,
                    eyeOffset: new Cesium.ConstantProperty(new Cesium.Cartesian3(0, 0, -100)),
                    disableDepthTestDistance: Number.POSITIVE_INFINITY,
                    point: { pixelSize: 12, color: Cesium.Color.fromCssColorString("#ff4444"),
                             outlineColor: Cesium.Color.WHITE, outlineWidth: 2,
                             disableDepthTestDistance: Number.POSITIVE_INFINITY },
                    label: { text: "点 " + (App._plotIdCounter || 0), font: "14px Microsoft YaHei",
                             fillColor: Cesium.Color.WHITE, style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                             outlineWidth: 2, verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                             pixelOffset: new Cesium.Cartesian2(0, -10),
                             disableDepthTestDistance: Number.POSITIVE_INFINITY }
                });
                App.plotMgr.add({ type: "point", entity: pm,
                    positions: [{lng: lng, lat: lat, alt: 0}],
                    name: "点 " + (App._plotIdCounter || 0),
                    style: { color: "#ff4444", pixelSize: 12 } });
                App._plotIdCounter = (App._plotIdCounter || 0) + 1;
                App._stopPlotting();
                App.showToast("📍 点标记已添加", "success");
            } else if (mode === "label") {
                var text = prompt("请输入标签文字:", "标签");
                if (text) {
                    var lm = viewer.entities.add({
                        position: cartesian,
                        eyeOffset: new Cesium.ConstantProperty(new Cesium.Cartesian3(0, 0, -100)),
                        disableDepthTestDistance: Number.POSITIVE_INFINITY,
                        label: { text: text, font: "16px Microsoft YaHei", fillColor: Cesium.Color.WHITE,
                                 style: Cesium.LabelStyle.FILL_AND_OUTLINE, outlineWidth: 2,
                                 verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                                 pixelOffset: new Cesium.Cartesian2(0, -8),
                                 disableDepthTestDistance: Number.POSITIVE_INFINITY }
                    });
                    App.plotMgr.add({ type: "label", entity: lm,
                        positions: [{lng: lng, lat: lat, alt: 0}],
                        name: text, style: { color: "#FFFFFF", font: "16px Microsoft YaHei" } });
                    App.showToast("🏷 标签已添加", "success");
                }
                App._stopPlotting();
            } else if (mode === "polyline" || mode === "polygon") {
                tempPoints.push(cartesian);
                tempEntities.push(viewer.entities.add({
                    position: cartesian,
                    eyeOffset: new Cesium.ConstantProperty(new Cesium.Cartesian3(0, 0, -100)),
                    point: { pixelSize: 8, color: Cesium.Color.YELLOW,
                             disableDepthTestDistance: Number.POSITIVE_INFINITY }
                }));
                if (activeShape) viewer.entities.remove(activeShape);
                if (tempPoints.length >= 2) {
                    activeShape = viewer.entities.add({
                        polyline: { positions: raisePositions(tempPoints.slice(), 10), width: 2,
                                    material: Cesium.Color.fromCssColorString("#4fc3f7"),
                                    disableDepthTestDistance: Number.POSITIVE_INFINITY },
                        disableDepthTestDistance: Number.POSITIVE_INFINITY
                    });
                }
                if (mode === "polygon" && tempPoints.length >= 3) {
                    if (activeShape) viewer.entities.remove(activeShape);
                    activeShape = viewer.entities.add({
                        polygon: { hierarchy: raisePositions(tempPoints.slice(), 10),
                                   material: Cesium.Color.fromCssColorString("#4fc3f7").withAlpha(0.3),
                                   outline: true, outlineColor: Cesium.Color.fromCssColorString("#4fc3f7") },
                        disableDepthTestDistance: Number.POSITIVE_INFINITY
                    });
                }
            } else if (mode === "circle") {
                tempPoints[0] = cartesian;
                if (tempEntities.length === 0) {
                    tempEntities.push(viewer.entities.add({
                        position: raisePosition(cartesian, 10),
                        point: { pixelSize: 10, color: Cesium.Color.fromCssColorString("#ff4444"),
                                 outlineColor: Cesium.Color.WHITE, outlineWidth: 2,
                                 disableDepthTestDistance: Number.POSITIVE_INFINITY }
                    }));
                }
            }
        }, Cesium.ScreenSpaceEventType.LEFT_CLICK);

        if (mode === "circle") {
            handler.setInputAction(function (move) {
                if (tempPoints.length < 1) return;
                var cartesian = pickPosition(viewer, move.endPosition);
                if (!Cesium.defined(cartesian)) return;
                var radius = Cesium.Cartesian3.distance(tempPoints[0], cartesian);
                if (activeShape) viewer.entities.remove(activeShape);
                activeShape = viewer.entities.add({
                    position: raisePosition(tempPoints[0], 10),
                    ellipse: { semiMinorAxis: radius, semiMajorAxis: radius,
                               material: Cesium.Color.fromCssColorString("#4fc3f7").withAlpha(0.2),
                               outline: true, outlineColor: Cesium.Color.fromCssColorString("#4fc3f7") },
                    disableDepthTestDistance: Number.POSITIVE_INFINITY
                });
            }, Cesium.ScreenSpaceEventType.MOUSE_MOVE);
        }

        handler.setInputAction(function () {
            if (mode === "polyline" && tempPoints.length >= 2) {
                if (activeShape) viewer.entities.remove(activeShape);
                var pl = viewer.entities.add({
                    polyline: { positions: raisePositions(tempPoints.slice(), 10), width: 2,
                                material: Cesium.Color.fromCssColorString("#4fc3f7"),
                                disableDepthTestDistance: Number.POSITIVE_INFINITY },
                    disableDepthTestDistance: Number.POSITIVE_INFINITY
                });
                App.plotMgr.add({ type: "polyline", entity: pl,
                    positions: tempPoints.map(function(c) {
                        var g = Cesium.Cartographic.fromCartesian(c);
                        return {lng: Cesium.Math.toDegrees(g.longitude), lat: Cesium.Math.toDegrees(g.latitude), alt: 10};
                    }), name: "折线", style: { color: "#4fc3f7", width: 2 } });
                App.showToast("📏 折线已绘制", "success");
            } else if (mode === "polygon" && tempPoints.length >= 3) {
                var pg;
                if (activeShape) {
                    pg = activeShape;
                } else {
                    pg = viewer.entities.add({
                        polygon: { hierarchy: raisePositions(tempPoints.slice(), 10),
                                   material: Cesium.Color.fromCssColorString("#4fc3f7").withAlpha(0.3),
                                   outline: true, outlineColor: Cesium.Color.fromCssColorString("#4fc3f7") },
                        disableDepthTestDistance: Number.POSITIVE_INFINITY
                    });
                }
                App.plotMgr.add({ type: "polygon", entity: pg,
                    positions: tempPoints.map(function(c) {
                        var g = Cesium.Cartographic.fromCartesian(c);
                        return {lng: Cesium.Math.toDegrees(g.longitude), lat: Cesium.Math.toDegrees(g.latitude), alt: 10};
                    }), name: "多边形", style: { color: "#4fc3f7", alpha: 0.3 } });
                App.showToast("📐 多边形已绘制", "success");
            } else if (mode === "circle" && tempPoints.length >= 1 && activeShape) {
                var center = Cesium.Cartographic.fromCartesian(tempPoints[0]);
                App.plotMgr.add({ type: "circle", entity: activeShape,
                    positions: [{lng: Cesium.Math.toDegrees(center.longitude), lat: Cesium.Math.toDegrees(center.latitude), alt: 10}],
                    name: "圆形", style: { color: "#4fc3f7", radius: activeShape.ellipse.semiMajorAxis.getValue() } });
                App.showToast("⭕ 圆形已绘制", "success");
            }
            tempEntities.forEach(function (e) { viewer.entities.remove(e); });
            tempEntities = []; tempPoints = [];
            App._stopPlotting();
        }, Cesium.ScreenSpaceEventType.RIGHT_CLICK);
    };

    App._stopPlotting = function () {
        App._plotMode = null;
        App._plotPoints = [];
        if (App._plotHandler) {
            App._plotHandler.destroy();
            App._plotHandler = null;
        }
    };

    // ── 军标态势标绘（cesium-plot-js） ──
    var MIL_PLOT_NAMES = {
        FineArrow: "直箭头", AttackArrow: "进攻箭头", DoubleArrow: "双箭头",
        StraightArrow: "细直箭头", CurvedArrow: "曲线箭头",
        SquadCombat: "分队战斗", AssaultDirection: "突击方向",
        Sector: "扇形", Lune: "半月形", Polygon: "多边形",
        Circle: "圆形", Ellipse: "椭圆", Triangle: "三角形",
        FreehandLine: "自由线", FreehandPolygon: "自由面", Curve: "曲线"
    };

    function getMilPlots() {
        return App.plotMgr && App.plotMgr.listByTypePrefix
            ? App.plotMgr.listByTypePrefix("mil_") : [];
    }

    // 军标列表只展示本面板绘制的记录；删除时仍由 PlotManager 移除实际几何体。
    App.renderMilPlotList = function () {
        var list = document.getElementById("milPlotList");
        var count = document.getElementById("milPlotCount");
        var deleteLast = document.getElementById("btnMilDeleteLast");
        if (!list) return;
        var plots = getMilPlots();
        if (count) count.textContent = String(plots.length);
        if (deleteLast) deleteLast.disabled = plots.length === 0;
        list.textContent = "";
        if (!plots.length) {
            var empty = document.createElement("span");
            empty.className = "mil-plot-empty";
            empty.textContent = "暂无军标，选择下方图形后在地图绘制";
            list.appendChild(empty);
            return;
        }
        plots.slice().reverse().forEach(function (plot) {
            var row = document.createElement("div");
            row.className = "mil-plot-item";
            var label = document.createElement("span");
            label.textContent = plot.name || MIL_PLOT_NAMES[plot.type.slice(4)] || "军标";
            var remove = document.createElement("button");
            remove.type = "button";
            remove.className = "mil-plot-remove";
            remove.setAttribute("aria-label", "删除" + label.textContent);
            remove.title = "删除此军标";
            remove.textContent = "×";
            remove.addEventListener("click", function () { App.deleteMilPlot(plot.id); });
            row.appendChild(label);
            row.appendChild(remove);
            list.appendChild(row);
        });
    };

    App.deleteMilPlot = function (id) {
        var plot = getMilPlots().filter(function (item) { return item.id === id; })[0];
        if (!plot) return;
        App.plotMgr.remove(id);
        App.renderMilPlotList();
        App.showToast("已删除军标：" + (plot.name || "军标"), "success");
    };

    App.deleteLastMilPlot = function () {
        var plots = getMilPlots();
        if (plots.length) App.deleteMilPlot(plots[plots.length - 1].id);
    };

    App.startMilPlot = function (type) {
        if (!window.CesiumPlot) {
            App.showToast("❌ 军标库未加载", "error");
            return;
        }
        // CesiumPlot 可能是数组(按序)或命名对象
        var Cls = window.CesiumPlot[type];
        if (!Cls && Array.isArray(window.CesiumPlot)) {
            // 数组模式：查找类名匹配的构造函数
            for (var i = 0; i < window.CesiumPlot.length; i++) {
                if (window.CesiumPlot[i] && window.CesiumPlot[i].name === type) {
                    Cls = window.CesiumPlot[i]; break;
                }
            }
            // 兜底：按常用顺序映射
            if (!Cls) {
                var INDEX_MAP = { FineArrow:0, AttackArrow:1, DoubleArrow:2, StraightArrow:3, CurvedArrow:4,
                    SquadCombat:5, AssaultDirection:6, Sector:7, Lune:8,
                    Polygon:9, Circle:10, Ellipse:11, Triangle:12,
                    FreehandLine:13, FreehandPolygon:14, Curve:15, Rectangle:16, SwallowtailAttackArrow:17, SwallowtailSquadCombat:18 };
                var idx = INDEX_MAP[type];
                if (idx != null && window.CesiumPlot[idx]) Cls = window.CesiumPlot[idx];
            }
        }
        if (!Cls) {
            App.showToast("❌ 未知军标类型: " + type, "error");
            return;
        }
        App._stopPlotting();
        App._stopMapTool();
        App.showToast("🎖 点击地图绘制: " + (MIL_PLOT_NAMES[type] || type), "info");

        var color = Cesium.Color.fromCssColorString("#ff4444");
        var geom = new Cls(Cesium, App.viewer, {
            material: color.withAlpha(0.5),
            outlineMaterial: color,
            outlineWidth: 2
        });

        var plotName = MIL_PLOT_NAMES[type] || type;
        geom.on('drawEnd', function (points) {
            App.plotMgr.add({
                type: 'mil_' + type,
                entity: null,
                geometry: geom,
                positions: (points || []).map(function (p) {
                    return {lng: p.lng || p.longitude || 0, lat: p.lat || p.latitude || 0, alt: p.alt || 0};
                }),
                name: plotName,
                style: { color: '#ff4444' }
            });
            App.renderMilPlotList();
            App.showToast("🎖 " + plotName + " 绘制完成", "success");
        });
    };

    // ── 回放进度条拖拽 ──
    App._replaySeeking = false;

    App.replaySeekStart = function (e) {
        App._replaySeeking = true;
        App.replaySeekMove(e);
    };

    App.replaySeekMove = function (e) {
        if (!App._replaySeeking) return;
        var wrap = document.getElementById("rpProgressWrap");
        if (!wrap) return;
        var rect = wrap.getBoundingClientRect();
        var percent = Math.max(0, Math.min(100, ((e.clientX - rect.left) / rect.width) * 100));
        percent = Math.round(percent);
        document.getElementById("rpFill").style.width = percent + "%";
        document.getElementById("rpThumb").style.left = percent + "%";
    };

    App.replaySeekEnd = function (e) {
        if (!App._replaySeeking) return;
        App._replaySeeking = false;
        var wrap = document.getElementById("rpProgressWrap");
        if (!wrap) return;
        var rect = wrap.getBoundingClientRect();
        var percent = Math.max(0, Math.min(100, ((e.clientX - rect.left) / rect.width) * 100));
        percent = Math.round(percent);
        App.sendToBackend({ action: "replaySeek", percent: percent });
    };

    App.showToast = function (msg, type) {
        type = type || "info";
        var old = document.getElementById("appToast");
        if (old) old.remove();
        var toast = document.createElement("div");
        toast.id = "appToast";
        toast.className = "app-toast toast-" + type;
        toast.textContent = msg;
        document.body.appendChild(toast);
        setTimeout(function () {
            if (toast.parentNode) toast.remove();
        }, 3500);
    };

    // ── 面板拖动 ──
    App.makeDraggable = function (panelId, headerSelector) {
        var panel = document.getElementById(panelId);
        if (!panel) return;
        var header = panel.querySelector(headerSelector || ".sp-header,.detail-header");
        if (!header) return;
        header.style.cursor = "move";
        header.style.userSelect = "none";

        var offsetX = 0, offsetY = 0, dragging = false;

        header.addEventListener("mousedown", function (e) {
            if (e.target.tagName === "BUTTON") return; // 不拦截按钮点击
            dragging = true;
            var rect = panel.getBoundingClientRect();
            offsetX = e.clientX - rect.left;
            offsetY = e.clientY - rect.top;
            panel.style.transition = "none";
            e.preventDefault();
        });

        window.addEventListener("mousemove", function (e) {
            if (!dragging) return;
            panel.style.left = (e.clientX - offsetX) + "px";
            panel.style.top = (e.clientY - offsetY) + "px";
            panel.style.right = "auto";
            panel.style.bottom = "auto";
        });

        window.addEventListener("mouseup", function () {
            if (!dragging) return;
            dragging = false;
            panel.style.transition = "";
        });
    };

    // 态势页面的类型、星座和详情面板固定在左右侧栏中。

    // ── 卫星运动开关 ──
    App.toggleSatMotionUI = function () {
        var btn = document.getElementById("btnToggleMotion");
        if (typeof App.toggleSatMotion !== "function") return;
        var on = App.toggleSatMotion();
        if (btn) {
            if (on) {
                btn.style.background = "#1a3a1a";
                btn.style.color = "#4caf50";
                btn.title = "卫星运动：开";
                btn.innerHTML = "🛰 运动中";
            } else {
                btn.style.background = "#303036";
                btn.style.color = "#888";
                btn.title = "卫星运动：关";
                btn.innerHTML = "🛰 运动";
            }
        }
    };

})();
