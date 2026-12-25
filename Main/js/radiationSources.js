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
    var viewer, layer, collection, markers, meta, active = false;
    var sourcePrimitives = new Map(), sourceVisibility = new Map();
    var sourceTracks = new Map(), sourceMarkers = new Map(), symbolImages = new Map();
    var selectedSourceId = null, selectedLine = null, lastPulseAt = 0;
    var playbackToa = null, displayedToa = null, playbackMotionFrame = null;
    var pointSize = 5, markerScale = 0.82;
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

    function effectiveCategory(group) {
        return group.reviewCategory || group.matchedType ||
            (group.classification && group.classification.deviceCategory) || "unknown";
    }

    function symbolImage(sourceId, category) {
        var key = sourceId + ":" + category;
        if (!symbolImages.has(key)) {
            symbolImages.set(key, App.createRadiationMilitarySymbol(sourceId, category, colorCss(sourceId)));
        }
        return symbolImages.get(key);
    }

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
                if (sourceVisibility.get(id)) {
                    for (var point of points) if (point.show) ++visiblePoints;
                }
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

    // 航迹点始终保留作空间参考；时间轴只移动每组的军标。
    function refreshLayerVisibility() {
        sourcePrimitives.forEach(function (points, id) {
            var groupVisible = sourceVisibility.get(id) === true;
            for (var point of points) point.show = groupVisible;
        });
        updateMarkerPositions();
        updateSelectedLineVisibility();
        updateVisiblePointStatus();
        if (viewer) viewer.scene.requestRender();
    }

    function trackPositionAtTime(track, toa) {
        if (!track.length || (toa !== null && toa < track[0].toa)) return null;
        if (toa === null || toa >= track[track.length - 1].toa) return track[track.length - 1].position;
        // 二分定位当前 TOA 所在的航段，再按时间比例沿测地线插值，保持航段内匀速。
        var left = 0, right = track.length;
        while (left < right) {
            var middle = (left + right) >> 1;
            if (track[middle].toa <= toa) left = middle + 1;
            else right = middle;
        }
        var previous = track[left - 1], next = track[left];
        if (!next || next.toa <= previous.toa) return previous.position;
        var fraction = (toa - previous.toa) / (next.toa - previous.toa);
        if (previous.lon === next.lon && previous.lat === next.lat) {
            return Cesium.Cartesian3.fromDegrees(previous.lon, previous.lat,
                previous.altitude + (next.altitude - previous.altitude) * fraction);
        }
        var geodesic = new Cesium.EllipsoidGeodesic(
            Cesium.Cartographic.fromDegrees(previous.lon, previous.lat),
            Cesium.Cartographic.fromDegrees(next.lon, next.lat));
        var location = geodesic.interpolateUsingFraction(fraction);
        return Cesium.Cartesian3.fromRadians(location.longitude, location.latitude,
            previous.altitude + (next.altitude - previous.altitude) * fraction);
    }

    function updateMarkerPositions() {
        sourceTracks.forEach(function (track, id) {
            var marker = sourceMarkers.get(id);
            if (!marker) return;
            var position = trackPositionAtTime(track, displayedToa);
            // 仅当前选中且开启显示的辐射源，在时间轴对应位置绘制军标。
            marker.show = selectedSourceId === id && sourceVisibility.get(id) === true && position !== null;
            if (position) marker.position = position;
        });
        if (viewer) viewer.scene.requestRender();
    }

    function animatePlayback(frameTime) {
        playbackMotionFrame = null;
        var fraction = Math.min(1, Math.max(0, (frameTime - playbackMotionStart) / 180));
        // 线性推进 TOA，定位函数再沿每段测地线插值；经过转弯时仍沿原航迹移动。
        displayedToa = playbackMotionFrom + (playbackToa - playbackMotionFrom) * fraction;
        updateMarkerPositions();
        if (fraction < 1) playbackMotionFrame = requestAnimationFrame(animatePlayback);
    }

    var playbackMotionFrom = 0, playbackMotionStart = 0;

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
        var marker = sourceMarkers.get(selectedSourceId);
        if (marker) {
            marker.scale = markerScale;
            marker.show = false;
        }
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
        if (selectedSourceId === sourceId) {
            clearSelection();
        } else {
            clearSelection();
            selectedSourceId = sourceId;
            // Choosing a group makes it visible; the adjacent switch can still hide it independently.
            if (!active) {
                sourceVisibility.forEach(function (_, id) {
                    sourceVisibility.set(id, false);
                });
            }
            active = true;
            layer.show = true;
            sourceVisibility.set(sourceId, true);
            refreshLayerVisibility();
            rebuildSelectedLine();
            if (App.onRadiationSelectionChanged) App.onRadiationSelectionChanged(sourceId);
            var focused = focusCamera === false || focusOnRadiationSource(sourceId);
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
        var marker = sourceMarkers.get(sourceId);
        if (!sourceVisibility.get(sourceId) ||
            (!marker || picked.primitive !== marker) && (!points || points.indexOf(picked.primitive) === -1)) return false;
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
        var marker = sourceMarkers.get(selectedSourceId);
        if (marker) marker.scale = markerScale + 0.14 * wave;
        viewer.scene.requestRender();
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
                });
            }
        } else {
            active = false;
        }
        // PointPrimitiveCollection 没有集合级 show；外层 PrimitiveCollection 才能整体隐藏。
        if (layer) layer.show = active;
        refreshLayerVisibility();
        updateSelectedLineVisibility();
        syncVisibilityControls();
        updateVisiblePointStatus();
        if (viewer) viewer.scene.requestRender();
    };

    // Qt 后端完成文件解析与数据库操作；此处仅将返回的抽样点交给 Cesium 绘制。
    App.renderLocalRadiationData = function (groups, totalRecords, fileName) {
        if (!collection || !markers || typeof App.createRadiationMilitarySymbol !== "function")
            throw new Error("地球军标图层尚未初始化");
        active = true;
        layer.show = true;
        sourcePrimitives.clear();
        sourceVisibility.clear();
        sourceTracks.clear();
        sourceMarkers.clear();
        clearSelection();
        collection.removeAll();
        markers.removeAll();
        playbackToa = null;
        displayedToa = null;
        if (playbackMotionFrame !== null) cancelAnimationFrame(playbackMotionFrame);
        playbackMotionFrame = null;
        meta = { sources: groups, totalRecords: totalRecords };
        for (var group of groups) {
            sourceVisibility.set(group.id, true);
            var points = [];
            var track = [];
            for (var sample of group.samples) {
                var point = collection.add({
                    position: Cesium.Cartesian3.fromDegrees(sample.lon, sample.lat, sample.altitude || 0),
                    color: color(group.id), pixelSize: pointSize,
                    outlineColor: outlineColor(group.id), outlineWidth: 1,
                    id: { radiationSource: group.id, observation: sample.observation,
                        toa: sample.toa }
                });
                points.push(point);
                track.push({ lon: Number(sample.lon), lat: Number(sample.lat),
                    altitude: Number(sample.altitude) || 0, toa: Number(sample.toa),
                    observation: Number(sample.observation), position: point.position });
            }
            sourcePrimitives.set(group.id, points);
            track.sort(function (a, b) { return a.toa - b.toa || a.observation - b.observation; });
            sourceTracks.set(group.id, track);
            if (track.length) {
                sourceMarkers.set(group.id, markers.add({
                    position: track[track.length - 1].position,
                    image: symbolImage(group.id, effectiveCategory(group)),
                    scale: markerScale,
                    verticalOrigin: Cesium.VerticalOrigin.CENTER,
                    id: { radiationSource: group.id, militarySymbol: true }
                }));
            }
        }
        updateMarkerPositions();
        syncVisibilityControls();
        setStatus("本地文件 " + fileName + "：" + sourceMarkers.size + " 个分类军标 · " +
            collection.length.toLocaleString("zh-CN") + " 个航迹点 / " +
            totalRecords.toLocaleString("zh-CN") + " 条记录");
        viewer.scene.requestRender();
    };

    App.setRadiationPlaybackTime = function (toa) {
        playbackToa = toa == null || !Number.isFinite(Number(toa)) ? null : Number(toa);
        if (!meta) return;
        if (playbackMotionFrame !== null) cancelAnimationFrame(playbackMotionFrame);
        playbackMotionFrame = null;
        if (displayedToa === null || playbackToa === null || typeof requestAnimationFrame !== "function") {
            displayedToa = playbackToa;
            updateMarkerPositions();
            return;
        }
        playbackMotionFrom = displayedToa;
        playbackMotionStart = performance.now();
        if (playbackMotionFrom === playbackToa) return;
        playbackMotionFrame = requestAnimationFrame(animatePlayback);
    };

    App.setRadiationSourceCategory = function (sourceId, category) {
        var marker = sourceMarkers.get(Number(sourceId));
        if (!marker) return;
        marker.image = symbolImage(Number(sourceId), category || "unknown");
        if (viewer) viewer.scene.requestRender();
    };

    App.setRadiationSourceVisible = function (sourceId, show) {
        sourceId = Number(sourceId);
        if (!sourceVisibility.has(sourceId)) return;
        if (show && !active) {
            // A single switch used after "hide all" reopens only that group.
            sourceVisibility.forEach(function (_, id) {
                sourceVisibility.set(id, false);
            });
            active = true;
            layer.show = true;
        }
        sourceVisibility.set(sourceId, Boolean(show));
        refreshLayerVisibility();
        updateSelectedLineVisibility();
        syncVisibilityControls();
        updateVisiblePointStatus();
        if (viewer) viewer.scene.requestRender();
    };

    // 项目样例也交给 Qt 后端解析、比对并保存，地图只绘制返回的抽样点。
    App.restoreServerRadiationData = function () {
        return App.importProjectRadiationFile();
    };

    async function init() {
        viewer = App.viewer;
        if (!viewer || viewer.isDestroyed()) return;
        layer = viewer.scene.primitives.add(new Cesium.PrimitiveCollection({ show: false }));
        collection = layer.add(new Cesium.PointPrimitiveCollection());
        markers = layer.add(new Cesium.BillboardCollection());
        viewer.clock.onTick.addEventListener(animateSelection);
        setStatus("尚未读取辐射源，请从顶部“读取数据”选择文件");
    }

    if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", init);
    else init();
})();
