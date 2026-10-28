/* 辐射源图层默认为空；只有用户选择本地文件或主动加载项目样例后才读取点位。 */
var App = window.App || {};

(function () {
    "use strict";
    var palette = [
        "#ff5568", "#ffc93c", "#20ff5d", "#26baff",
        "#b775ff", "#ff63b0", "#ff9d28", "#83ff37",
        "#00e9c6", "#477dff", "#f36fff", "#ffb617",
        "#2dff94", "#38f8e1", "#b788ff", "#ff7868"
    ];
    var viewer, layer, collection, meta, active = false, requestId = 0, timer = null;
    var localMode = false, sourcePrimitives = new Map(), sourceVisibility = new Map();
    var selectedSourceId = null, selectedLine = null, lastPulseAt = 0;
    var pointSize = 5;
    var pulseBaseColor = Cesium.Color.fromCssColorString("#46ff78");
    var pulseColor = pulseBaseColor;
    var pulseOutlineColor = pulseBaseColor.withAlpha(0.7);
    var colors = palette.map(function (value) { return Cesium.Color.fromCssColorString(value); });
    var extraColors = new Map(), outlineColors = new Map();

    function colorCss(id) {
        return palette[id - 1] || "hsl(" + ((id * 137.508) % 360).toFixed(1) + ", 100%, 56%)";
    }

    function color(id) {
        if (colors[id - 1]) return colors[id - 1];
        if (!extraColors.has(id)) extraColors.set(id, Cesium.Color.fromCssColorString(colorCss(id)));
        return extraColors.get(id);
    }

    function outlineColor(id) {
        // 同色半透明描边保留小点的轮廓，同时避免黑边削弱深色地球上的亮度。
        if (!outlineColors.has(id)) outlineColors.set(id, color(id).withAlpha(0.55));
        return outlineColors.get(id);
    }

    App.radiationSourceColor = colorCss;

    function selectedSourceCount() {
        var count = 0;
        sourceVisibility.forEach(function (visible) { if (visible) ++count; });
        return count;
    }

    function syncVisibilityControls() {
        var selected = selectedSourceCount();
        var button = document.getElementById("btnRadiationLayer");
        var visible = active && selected > 0;
        button.classList.toggle("active", visible);
        button.classList.toggle("partial", visible && selected < sourceVisibility.size);
        button.setAttribute("aria-pressed", !visible ? "false" :
            selected === sourceVisibility.size ? "true" : "mixed");
        button.title = !active ? "显示辐射源（恢复上次分类选择）" :
            !selected ? "显示全部辐射源" :
            selected < sourceVisibility.size ? "部分辐射源已显示（点击隐藏全部）" : "隐藏全部辐射源";
        if (App.onRadiationVisibilityChanged) {
            App.onRadiationVisibilityChanged(active, sourceVisibility);
        }
    }

    function updateVisiblePointStatus() {
        if (!meta) return;
        var visiblePoints = 0;
        if (active) {
            sourcePrimitives.forEach(function (points, id) {
                if (sourceVisibility.get(id)) visiblePoints += points.length;
            });
        }
        setStatus(active ?
            "当前显示 " + selectedSourceCount() + " 组 · " +
            visiblePoints.toLocaleString("zh-CN") + " 个抽样点 / " +
            meta.totalRecords.toLocaleString("zh-CN") + " 条记录" :
            "已隐藏全部辐射源 · " + meta.totalRecords.toLocaleString("zh-CN") + " 条记录已读取");
    }

    App.getRadiationLayerState = function () {
        return { active: active, visibility: sourceVisibility, selectedSourceId: selectedSourceId };
    };

    function setStatus(message) {
        var label = document.getElementById("radiationReadStatus");
        if (label) label.textContent = message;
    }

    function removeSelectedLine() {
        if (selectedLine && viewer && !viewer.isDestroyed()) viewer.entities.remove(selectedLine);
        selectedLine = null;
    }

    function updateSelectedLineVisibility() {
        if (selectedLine) selectedLine.show = active && sourceVisibility.get(selectedSourceId) === true;
    }

    function restorePointAppearance(sourceId) {
        var points = sourcePrimitives.get(sourceId) || [];
        for (var point of points) {
            point.color = color(sourceId);
            point.pixelSize = pointSize;
            point.outlineColor = outlineColor(sourceId);
        }
    }

    function rebuildSelectedLine() {
        removeSelectedLine();
        if (selectedSourceId === null) return;
        var points = sourcePrimitives.get(selectedSourceId) || [];
        if (!points.length) return;
        // The displayed sample is sorted by firstInterceptTime (UTC seconds), then observation number.
        var ordered = points.slice().sort(function (a, b) {
            return a.id.toa - b.id.toa || a.id.observation - b.id.observation;
        });
        if (ordered.length > 1) {
            selectedLine = viewer.entities.add({
                polyline: {
                    positions: ordered.map(function (point) { return point.position; }),
                    width: 4,
                    arcType: Cesium.ArcType.GEODESIC,
                    material: new Cesium.PolylineGlowMaterialProperty({
                        glowPower: 0.24,
                        color: new Cesium.CallbackProperty(function () { return pulseColor; }, false)
                    })
                }
            });
            updateSelectedLineVisibility();
        }
        for (var point of points) {
            point.color = pulseColor;
            point.pixelSize = 7;
            point.outlineColor = pulseOutlineColor;
        }
        viewer.scene.requestRender();
    }

    function clearSelection() {
        if (selectedSourceId !== null) restorePointAppearance(selectedSourceId);
        selectedSourceId = null;
        removeSelectedLine();
        if (App.onRadiationSelectionChanged) App.onRadiationSelectionChanged(null);
    }

    function flyToRadiationPosition(lon, lat) {
        if (!viewer || viewer.isDestroyed() || !Number.isFinite(lon) || !Number.isFinite(lat) ||
            lon < -180 || lon > 180 || lat < -90 || lat > 90) return false;
        // 200 km 是相对地表的相机高度，点击点位和列表定位共用同一视角。
        if (App._resetAutoRotationIdle) App._resetAutoRotationIdle();
        viewer.camera.flyTo({
            destination: Cesium.Cartesian3.fromDegrees(lon, lat, 200000),
            orientation: {
                heading: 0,
                pitch: Cesium.Math.toRadians(-90),
                roll: 0
            },
            duration: 1.2
        });
        return true;
    }

    function focusOnRadiationSource(sourceId) {
        if (!meta || !viewer || viewer.isDestroyed()) return false;
        var group = meta.sources.find(function (source) { return Number(source.id) === sourceId; });
        if (!group) return false;
        var lon = Number(group.centerLon), lat = Number(group.centerLat);
        if (!Number.isFinite(lon) || !Number.isFinite(lat)) {
            var samples = group.samples || [];
            if (!samples.length) return false;
            // Circular longitude averaging keeps a track crossing the date line centered correctly.
            var east = 0, north = 0, latitudeSum = 0;
            for (var sample of samples) {
                var radians = Cesium.Math.toRadians(sample.lon);
                east += Math.sin(radians);
                north += Math.cos(radians);
                latitudeSum += sample.lat;
            }
            lon = Cesium.Math.toDegrees(Math.atan2(east, north));
            lat = latitudeSum / samples.length;
        }
        return flyToRadiationPosition(lon, lat);
    }

    function focusOnRadiationPoint(point) {
        if (!point || !point.position) return false;
        var location = Cesium.Cartographic.fromCartesian(point.position);
        return location && flyToRadiationPosition(
            Cesium.Math.toDegrees(location.longitude), Cesium.Math.toDegrees(location.latitude));
    }

    App.selectRadiationSource = function (sourceId, focusCamera) {
        sourceId = Number(sourceId);
        if (!sourceVisibility.has(sourceId)) return;
        ++requestId; // Ignore a pending viewport response for the previously selected group.
        if (selectedSourceId === sourceId) {
            clearSelection();
            if (!localMode) scheduleRefresh();
        } else {
            clearSelection();
            selectedSourceId = sourceId;
            // Choosing a group makes it visible; the adjacent switch can still hide it independently.
            if (!active) {
                sourceVisibility.forEach(function (_, id) {
                    sourceVisibility.set(id, false);
                    var otherPoints = sourcePrimitives.get(id) || [];
                    for (var otherPoint of otherPoints) otherPoint.show = false;
                });
            }
            active = true;
            layer.show = true;
            sourceVisibility.set(sourceId, true);
            var points = sourcePrimitives.get(sourceId) || [];
            for (var point of points) point.show = true;
            rebuildSelectedLine();
            if (App.onRadiationSelectionChanged) App.onRadiationSelectionChanged(sourceId);
            var focused = focusCamera === false || focusOnRadiationSource(sourceId);
            if (!localMode) scheduleRefresh();
        }
        syncVisibilityControls();
        updateVisiblePointStatus();
        if (selectedSourceId !== null && !focused) {
            setStatus("辐射源 " + selectedSourceId + " 无有效定位，无法跳转视角");
        }
        if (viewer) viewer.scene.requestRender();
    };

    // 点位的 Cesium pick id 保存分组编号；校验 primitive 避免误选其他图层。
    App.selectRadiationSourceFromPick = function (picked) {
        if (!active || !picked || !picked.id || !picked.primitive ||
            App._mapToolMode || App._plotMode) return false;
        var sourceId = Number(picked.id.radiationSource);
        var points = sourcePrimitives.get(sourceId);
        if (!points || !sourceVisibility.get(sourceId) || points.indexOf(picked.primitive) === -1) return false;
        if (App.toggleRadiationReadPanel) App.toggleRadiationReadPanel(true);
        // 地图上再次点击同组点仍保持选中；列表按钮保留原有的再次点击取消行为。
        if (selectedSourceId !== sourceId) App.selectRadiationSource(sourceId, false);
        else if (App.onRadiationSelectionChanged) App.onRadiationSelectionChanged(sourceId);
        if (!focusOnRadiationPoint(picked.primitive) && !focusOnRadiationSource(sourceId)) {
            setStatus("辐射源 " + sourceId + " 无有效定位，无法跳转视角");
        }
        return true;
    };

    function animateSelection() {
        if (selectedSourceId === null || !active || !sourceVisibility.get(selectedSourceId) ||
            !viewer || viewer.isDestroyed()) return;
        var now = Date.now();
        if (now - lastPulseAt < 65) return;
        lastPulseAt = now;
        var wave = (Math.sin(now * Math.PI * 2 / 1600) + 1) / 2;
        pulseColor = pulseBaseColor.withAlpha(0.78 + 0.22 * wave);
        var points = sourcePrimitives.get(selectedSourceId) || [];
        for (var point of points) {
            point.color = pulseColor;
            point.pixelSize = 6 + 2 * wave;
        }
        viewer.scene.requestRender();
    }

    function visibleBounds() {
        // 远景始终取全球样本；近景重新取视野内点，放大后保留更多局部细节。
        if (viewer.camera.positionCartographic.height > 8000000) return "";
        var rectangle = viewer.camera.computeViewRectangle(viewer.scene.globe.ellipsoid);
        if (!rectangle) return "";
        var west = Cesium.Math.toDegrees(rectangle.west);
        var east = Cesium.Math.toDegrees(rectangle.east);
        var south = Cesium.Math.toDegrees(rectangle.south);
        var north = Cesium.Math.toDegrees(rectangle.north);
        if (west >= east || west < -180 || east > 180 || south >= north) return "";
        return "west=" + west.toFixed(3) + "&south=" + south.toFixed(3) +
            "&east=" + east.toFixed(3) + "&north=" + north.toFixed(3) + "&";
    }

    async function refreshPoints() {
        if (!active || localMode || !meta || !viewer || viewer.isDestroyed()) return;
        var currentRequest = ++requestId;
        var query = (selectedSourceId === null ? visibleBounds() : "") + "maxPoints=48000";
        setStatus("正在读取当前视野…");
        try {
            var response = await fetch("/api/radiation/points?" + query, { cache: "no-store" });
            if (!response.ok) throw new Error("HTTP " + response.status);
            var buffer = await response.arrayBuffer();
            if (currentRequest !== requestId || !active) return;
            // Older deployed Qt plugins may omit altitude (17 bytes) or both altitude and TOA (13 bytes).
            var stride = meta.pointRecordSize === 21 ? 21 : meta.pointRecordSize === 17 ? 17 : 13;
            if (buffer.byteLength % stride !== 0) throw new Error("点位数据格式错误");
            var data = new DataView(buffer);
            removeSelectedLine();
            collection.removeAll();
            sourcePrimitives.clear();
            for (var offset = 0; offset < buffer.byteLength; offset += stride) {
                var id = data.getUint8(offset);
                if (id < 1) continue;
                var observation = data.getUint32(offset + 9, true);
                var point = collection.add({
                    position: Cesium.Cartesian3.fromDegrees(
                        data.getInt32(offset + 1, true) / 1e6,
                        data.getInt32(offset + 5, true) / 1e6,
                        stride === 21 ? data.getUint32(offset + 17, true) : 10000),
                    color: color(id), pixelSize: pointSize,
                    outlineColor: outlineColor(id), outlineWidth: 1,
                    show: sourceVisibility.get(id) !== false,
                    id: { radiationSource: id, observation: observation,
                        toa: stride >= 17 ? data.getUint32(offset + 13, true) : observation }
                });
                if (!sourcePrimitives.has(id)) sourcePrimitives.set(id, []);
                sourcePrimitives.get(id).push(point);
            }
            rebuildSelectedLine();
            viewer.scene.requestRender();
            syncVisibilityControls();
            updateVisiblePointStatus();
        } catch (error) {
            if (currentRequest === requestId) setStatus("读取失败：" + error.message);
        }
    }

    function scheduleRefresh() {
        if (!active || localMode) return;
        clearTimeout(timer);
        timer = setTimeout(refreshPoints, 350);
    }

    App.toggleRadiationLayer = function () {
        if (!meta) {
            if (App.toggleRadiationReadPanel) App.toggleRadiationReadPanel(true);
            setStatus("尚未读取辐射源，请选择本地文件");
            return;
        }
        var selected = selectedSourceCount();
        if (!active || selected === 0) {
            active = true;
            // 各组全被手动取消时，总开关提供一键恢复全部的入口。
            if (selected === 0) {
                sourceVisibility.forEach(function (_, id) {
                    sourceVisibility.set(id, true);
                    var points = sourcePrimitives.get(id) || [];
                    for (var point of points) point.show = true;
                });
            }
        } else {
            active = false;
        }
        ++requestId;
        // PointPrimitiveCollection 没有集合级 show；外层 PrimitiveCollection 才能整体隐藏。
        if (layer) layer.show = active;
        updateSelectedLineVisibility();
        syncVisibilityControls();
        updateVisiblePointStatus();
        if (active && !localMode) scheduleRefresh();
        if (viewer) viewer.scene.requestRender();
    };

    // 本地文件已在浏览器内分块解析；仅把各组的有限样本交给 Cesium 绘制。
    App.renderLocalRadiationData = function (groups, totalRecords, fileName) {
        if (!collection) throw new Error("地球图层尚未初始化");
        ++requestId;
        clearTimeout(timer);
        localMode = true;
        active = true;
        layer.show = true;
        sourcePrimitives.clear();
        sourceVisibility.clear();
        clearSelection();
        collection.removeAll();
        meta = { sources: groups, totalRecords: totalRecords };
        for (var group of groups) {
            sourceVisibility.set(group.id, true);
            var points = [];
            for (var sample of group.samples) {
                points.push(collection.add({
                    position: Cesium.Cartesian3.fromDegrees(sample.lon, sample.lat, sample.altitude || 0),
                    color: color(group.id), pixelSize: pointSize,
                    outlineColor: outlineColor(group.id), outlineWidth: 1,
                    id: { radiationSource: group.id, observation: sample.observation,
                        toa: sample.toa }
                }));
            }
            sourcePrimitives.set(group.id, points);
        }
        syncVisibilityControls();
        setStatus("本地文件 " + fileName + "：已显示 " + collection.length.toLocaleString("zh-CN") +
            " 点 / " + totalRecords.toLocaleString("zh-CN") + " 条记录");
        viewer.scene.requestRender();
    };

    App.setRadiationSourceVisible = function (sourceId, show) {
        sourceId = Number(sourceId);
        if (!sourceVisibility.has(sourceId)) return;
        if (show && !active) {
            // A single switch used after "hide all" reopens only that group.
            sourceVisibility.forEach(function (_, id) {
                sourceVisibility.set(id, false);
                var otherPoints = sourcePrimitives.get(id) || [];
                for (var otherPoint of otherPoints) otherPoint.show = false;
            });
            active = true;
            layer.show = true;
        }
        sourceVisibility.set(sourceId, Boolean(show));
        var points = sourcePrimitives.get(sourceId) || [];
        for (var point of points) point.show = show;
        updateSelectedLineVisibility();
        syncVisibilityControls();
        updateVisiblePointStatus();
        if (viewer) viewer.scene.requestRender();
    };

    App.restoreServerRadiationData = async function () {
        // 项目中的模拟样例只能在用户明确点击后读取，启动和相机移动均不会触发请求。
        var requestedAt = ++requestId;
        var readStatus = document.getElementById("radiationReadStatus");
        if (readStatus) readStatus.textContent = "正在读取项目样例…";
        try {
            var response = await fetch("/api/radiation/meta", { cache: "no-store" });
            if (!response.ok) throw new Error("HTTP " + response.status);
            var serverMeta = await response.json();
            if (serverMeta.sourceCount !== 32 || serverMeta.recordSize !== 348 ||
                !Array.isArray(serverMeta.sources) || serverMeta.sources.length !== 32) {
                throw new Error("项目样例清单格式错误");
            }
            if (requestedAt !== requestId) return;
            if (App.classifyRadiationGroups) {
                if (readStatus) readStatus.textContent = "项目样例已读取，正在与数据库比对…";
                var classification = await App.classifyRadiationGroups(serverMeta.sources);
                if (requestedAt !== requestId) return;
                serverMeta.classifiedCount = classification.matched;
                serverMeta.classificationError = classification.error;
            }
            localMode = false;
            sourcePrimitives.clear();
            sourceVisibility.clear();
            clearSelection();
            serverMeta.sources.forEach(function (source) { sourceVisibility.set(source.id, true); });
            collection.removeAll();
            active = true;
            layer.show = true;
            meta = serverMeta;
            if (App.onServerRadiationRestored) App.onServerRadiationRestored(serverMeta);
            syncVisibilityControls();
            refreshPoints();
        } catch (error) {
            if (requestedAt !== requestId) return;
            setStatus("项目样例读取失败：" + error.message);
            if (readStatus) readStatus.textContent = "项目样例读取失败：" + error.message;
        }
    };

    async function init() {
        viewer = App.viewer;
        if (!viewer || viewer.isDestroyed()) return;
        layer = viewer.scene.primitives.add(new Cesium.PrimitiveCollection({ show: false }));
        collection = layer.add(new Cesium.PointPrimitiveCollection());
        viewer.camera.moveEnd.addEventListener(scheduleRefresh);
        viewer.clock.onTick.addEventListener(animateSelection);
        setStatus("尚未读取辐射源，请从顶部“读取数据”选择文件");
    }

    if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", init);
    else init();
})();
