/* 天地图全球注记与境界：叠加在当前底图上，切换底图后自动恢复。 */
var App = window.App || {};

(function () {
    "use strict";

    var viewer = App.viewer;
    if (!viewer || !window.Cesium) return;

    var layers = viewer.scene.imageryLayers;
    var button = document.getElementById("btnWorldLabels");
    var attribution = document.getElementById("worldMapAttribution");
    var boundaryLayer = null;
    var labelLayer = null;
    var syncTimer = null;
    var warned = false;
    var storageKey = "gis-tianditu-tk";
    var throttleKey = "gis-tianditu-limit-until";
    var pauseReason = "";

    function readStoredKey() {
        try { return window.localStorage.getItem(storageKey) || ""; }
        catch (error) { return ""; }
    }

    function saveStoredKey(value) {
        try { window.localStorage.setItem(storageKey, value); }
        catch (error) { console.warn("[worldLabels] 无法保存本地 tk", error); }
    }

    function getKey() {
        var configured = window.GIS_MAP_SERVICES && window.GIS_MAP_SERVICES.tiandituTk;
        return String(configured || readStoredKey()).trim();
    }

    // 限流后跨页面保留短暂冷却；用户仍可通过“地”按钮手动重试。
    try {
        if (Number(window.localStorage.getItem(throttleKey)) > Date.now())
            pauseReason = "天地图 tk 已限流，稍后点击重试";
    } catch (error) { /* 禁用本地存储时只在当前页面暂停。 */ }
    var enabled = Boolean(getKey()) && !pauseReason;

    function updateButton() {
        if (!button) return;
        var visible = enabled && !App.OFFLINE_MODE;
        button.classList.toggle("active", visible);
        button.setAttribute("aria-pressed", visible ? "true" : "false");
        button.title = pauseReason || (!getKey() ? "配置天地图 tk 并显示全球地名"
            : App.OFFLINE_MODE ? "地名已暂停：切换在线底图后自动恢复"
            : enabled ? "隐藏全球地名与边界" : "显示全球地名与边界");
        if (attribution) attribution.hidden = !enabled || App.OFFLINE_MODE;
    }

    function removeOverlay() {
        if (labelLayer && layers.contains(labelLayer)) layers.remove(labelLayer);
        if (boundaryLayer && layers.contains(boundaryLayer)) layers.remove(boundaryLayer);
        labelLayer = null;
        boundaryLayer = null;
    }

    function pauseForRateLimit() {
        pauseReason = "天地图 tk 已限流，稍后点击重试";
        enabled = false;
        try { window.localStorage.setItem(throttleKey, String(Date.now() + 15 * 60 * 1000)); }
        catch (error) { /* 当前页面仍会暂停请求。 */ }
        scheduleSync();
        if (App.showToast) App.showToast("天地图 tk 已限流（429），注记请求已暂停", "warn");
    }

    // Cesium 的图片错误通常不带 HTTP 状态；仅在首次失败时诊断一张瓦片。
    async function diagnoseTileFailure(layerName, event, key) {
        var status = event && event.error && event.error.statusCode;
        if (!status && event && Number.isFinite(event.x) && Number.isFinite(event.y) && Number.isFinite(event.level)) {
            var url = "https://t0.tianditu.gov.cn/" + layerName + "_w/wmts?tk=" + encodeURIComponent(key) +
                "&SERVICE=WMTS&REQUEST=GetTile&VERSION=1.0.0&LAYER=" + layerName +
                "&STYLE=default&TILEMATRIXSET=w&FORMAT=tiles&TILEMATRIX=" + event.level +
                "&TILEROW=" + event.y + "&TILECOL=" + event.x;
            try {
                var response = await fetch(url, { mode: "cors", cache: "no-store" });
                status = response.status;
                if (status === 429) {
                    var payload = await response.json().catch(function () { return {}; });
                    if (payload.code === 302010 || /限流/.test(payload.msg || "")) {
                        pauseForRateLimit();
                        return;
                    }
                }
            } catch (error) { /* CORS 或网络故障会落到通用提示。 */ }
        }
        if (status === 429) pauseForRateLimit();
        else if (status === 401 || status === 403) {
            if (App.showToast) App.showToast("天地图 tk 授权失败，请检查应用类型和访问域名", "warn");
        } else if (App.showToast) {
            App.showToast("天地图" + (layerName === "ibo" ? "境界" : "注记") + "请求失败，请检查网络与服务状态", "warn");
        }
    }

    function createProvider(layerName, key) {
        var provider = new Cesium.WebMapTileServiceImageryProvider({
            // Cesium 1.60 把含 {s} 的 URL 视为 REST 模板，因而不会追加 WMTS 的瓦片参数。
            url: "https://t0.tianditu.gov.cn/" + layerName + "_w/wmts?tk=" + encodeURIComponent(key),
            layer: layerName,
            style: "default",
            format: "tiles",
            tileMatrixSetID: "w",
            tilingScheme: new Cesium.WebMercatorTilingScheme(),
            maximumLevel: 18,
            credit: new Cesium.Credit("天地图")
        });
        // mapConfig 会压暗普通底图，透明地名图层须保持原来的亮度和颜色。
        provider._gisReferenceOverlay = true;
        if (provider.errorEvent && provider.errorEvent.addEventListener) {
            provider.errorEvent.addEventListener(function (event) {
                if (warned) return;
                warned = true;
                console.warn("[worldLabels] 天地图" + layerName + "瓦片请求失败，HTTP 状态：",
                    event && event.error && event.error.statusCode || "待诊断");
                diagnoseTileFailure(layerName, event, key);
            });
        }
        return provider;
    }

    function syncOverlay() {
        syncTimer = null;
        updateButton();
        if (!enabled || !getKey() || App.OFFLINE_MODE) {
            removeOverlay();
            viewer.scene.requestRender();
            return;
        }

        // 境界在下，地名在上；原生底图切换器清空图层时在下一轮恢复。
        if (!boundaryLayer || !layers.contains(boundaryLayer)) {
            boundaryLayer = layers.addImageryProvider(createProvider("ibo", getKey()));
        }
        if (!labelLayer || !layers.contains(labelLayer)) {
            labelLayer = layers.addImageryProvider(createProvider("cia", getKey()));
        }
        layers.raiseToTop(boundaryLayer);
        layers.raiseToTop(labelLayer);
        viewer.scene.requestRender();
    }

    function scheduleSync() {
        if (syncTimer !== null) return;
        syncTimer = setTimeout(syncOverlay, 0);
    }

    layers.layerAdded.addEventListener(function (layer) {
        if (!layer.imageryProvider || !layer.imageryProvider._gisReferenceOverlay) scheduleSync();
    });
    layers.layerRemoved.addEventListener(function (layer) {
        if (!layer.imageryProvider || !layer.imageryProvider._gisReferenceOverlay) scheduleSync();
    });

    App.toggleWorldLabels = function () {
        if (!getKey()) {
            var input = window.prompt("请输入天地图浏览器端 tk（仅保存在本机浏览器）", "");
            if (!input || !input.trim()) return;
            saveStoredKey(input.trim());
        }
        if (pauseReason) {
            pauseReason = "";
            try { window.localStorage.removeItem(throttleKey); }
            catch (error) { /* 本次点击仍可重试。 */ }
        }
        enabled = !enabled;
        warned = false;
        scheduleSync();
    };

    // 地图初始化会延迟 500 ms 替换底图，因此这里先排队并监听图层变化。
    scheduleSync();
})();
