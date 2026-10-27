var App = window.App || {};

(function () {
    var ws = null;
    var wsReconnectTimer = null;
    var CATALOG_PREFIX = "CATALOG:";
    var _catalogLoaded = false;
    var _catalogFallbackTimer = null;
    var AUTO_LOAD_OMM = false;
    // 供右侧总览卡片显示连接状态；不代表卫星目录已载入数据。
    App.wsConnected = false;

    App.sendToBackend = function (msg) {
        if (ws && ws.readyState === WebSocket.OPEN) {
            ws.send(JSON.stringify(msg));
            console.log("[WS] send", msg.action);
        } else {
            console.warn("[WS] not connected, cannot send command");
        }
    };

    function toast(text, level) {
        if (typeof App.showToast === "function") App.showToast(text, level || "info");
    }

    function dispatchMessage(msg) {
        if (typeof App.handleKeepTrackMessage === "function" && App.handleKeepTrackMessage(msg)) return;

        if (Array.isArray(msg)) {
            if (typeof App.handleTargetData === "function") App.handleTargetData(msg);
            return;
        }

        if (msg.action === "targetUpdate") {
            if (typeof App.handleTargetData === "function" && Array.isArray(msg.targets)) App.handleTargetData(msg.targets);
        } else if (msg.action === "removeEntity") {
            if (typeof App.handleRemoveEntity === "function") App.handleRemoveEntity(msg.id);
        } else if (msg.action === "setVisible") {
            if (typeof App.handleSetVisible === "function") App.handleSetVisible(msg.id, msg.visible);
        } else if (msg.action === "recordStarted") {
            toast("Recording UDP data...", "info");
        } else if (msg.action === "recordStopped") {
            toast("Recording stopped", "info");
        } else if (msg.action === "recordFinished") {
            var status = msg.status === "ok" ? "Done" : "Warning";
            var fileInfo = msg.filePath ? "\nFile: " + msg.filePath : "";
            toast(status + " recording finished" + fileInfo, msg.status === "ok" ? "success" : "warn");
        } else if (msg.action === "replayStart") {
            App._replayMode = true;
            if (typeof App.clearAllEntities === "function") App.clearAllEntities();
            if (App.viewer && App.viewer.clock) App.viewer.clock.shouldAnimate = true;
            if (typeof App.showReplayPanel === "function") App.showReplayPanel(true, msg.speed || 1);
            if (typeof App.updateReplayProgress === "function") App.updateReplayProgress(0, 0, 1);
            toast("Replay started", "info");
        } else if (msg.action === "replayProgress") {
            if (typeof App.updateReplayProgress === "function") App.updateReplayProgress(msg.percent, msg.current, msg.total);
        } else if (msg.action === "replayPaused") {
            if (App.viewer && App.viewer.clock) App.viewer.clock.shouldAnimate = false;
            if (typeof App.setReplayPauseBtn === "function") App.setReplayPauseBtn(false);
            toast("Replay paused", "info");
        } else if (msg.action === "replayResumed") {
            if (App.viewer && App.viewer.clock) App.viewer.clock.shouldAnimate = true;
            if (typeof App.setReplayPauseBtn === "function") App.setReplayPauseBtn(true);
            toast("Replay resumed", "info");
        } else if (msg.action === "replayStop") {
            App._replayMode = false;
            if (App.viewer && App.viewer.clock) App.viewer.clock.shouldAnimate = true;
            if (typeof App.clearAllEntities === "function") App.clearAllEntities();
            if (typeof App.showReplayPanel === "function") App.showReplayPanel(false);
            toast("Replay stopped", "info");
        } else if (msg.action === "replaySpeedChanged") {
            var label = document.getElementById("rpSpeedLabel");
            if (label) label.textContent = "Speed " + msg.speed + "x";
        }
    }

    function handleCatalogText(text, source) {
        if (!AUTO_LOAD_OMM) {
            console.log("[WS] OMM catalog auto-load disabled; skip " + source);
            return;
        }
        if (App._pauseOmmData || App._useKeepTrackRealtime) {
            console.log("[WS] OMM catalog ignored while KeepTrack realtime mode is active");
            return;
        }
        _catalogLoaded = true;
        if (_catalogFallbackTimer) { clearTimeout(_catalogFallbackTimer); _catalogFallbackTimer = null; }
        console.log("[WS] OMM catalog loaded from " + source + ", size=" + (text.length / 1024 / 1024).toFixed(1) + " MB");
        if (typeof App.importOmmText === "function") App.importOmmText(text);
    }

    function connect() {
        var wsUrl = "ws://" + (window.location.hostname || "localhost") + ":8081";
        console.log("[WS] connecting " + wsUrl + " ...");
        ws = new WebSocket(wsUrl);

        ws.onopen = function () {
            console.log("[WS] connected");
            App.wsConnected = true;
            if (typeof App.onMissionConnectionChange === "function") App.onMissionConnectionChange(true);
            if (wsReconnectTimer) {
                clearTimeout(wsReconnectTimer);
                wsReconnectTimer = null;
            }
        };

        ws.onmessage = function (event) {
            if (typeof event.data === "string" && event.data.indexOf(CATALOG_PREFIX) === 0) {
                handleCatalogText(event.data.substring(CATALOG_PREFIX.length), "websocket");
                return;
            }

            try {
                var msg = JSON.parse(event.data);
                dispatchMessage(msg);
            } catch (e) {
                console.warn("[WS] JSON parse failed:", e);
            }
        };

        ws.onclose = function () {
            console.warn("[WS] disconnected, reconnecting in 3s...");
            App.wsConnected = false;
            if (typeof App.onMissionConnectionChange === "function") App.onMissionConnectionChange(false);
            ws = null;
            wsReconnectTimer = setTimeout(connect, 3000);
        };

        ws.onerror = function () {
            if (ws) ws.close();
        };
    }

    connect();

    _catalogFallbackTimer = setTimeout(function () {
        if (!AUTO_LOAD_OMM || _catalogLoaded || App._pauseOmmData || App._useKeepTrackRealtime) return;
        console.log("[WS] OMM websocket push timeout, fallback to HTTP catalog");
        fetch("/api/catalog")
            .then(function (r) { return r.ok ? r.text() : null; })
            .then(function (text) {
                if (text && text.length > 100 && !_catalogLoaded) handleCatalogText(text, "http");
            })
            .catch(function () {});
    }, 5000);
})();
