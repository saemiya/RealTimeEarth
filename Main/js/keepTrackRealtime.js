var App = window.App || {};

(function () {
    var RENDER_BATCH_DELAY = 90;
    var _queue = [];
    var _renderBusy = false;
    var _loaded = 0;
    var _total = 0;

    function button() {
        return document.getElementById("btnFetchKeepTrack");
    }

    function setButtonState(text, running) {
        var btn = button();
        if (!btn) return;
        btn.disabled = !!running;
        btn.classList.toggle("loading", !!running);
        var label = btn.querySelector(".kt-label");
        if (label) label.textContent = text;
        else btn.textContent = text;
    }

    function clearRealtimeTargets() {
        if (App.viewer && App.viewer.scene && App._orbitPrimitives) {
            Object.keys(App._orbitPrimitives).forEach(function (key) {
                var item = App._orbitPrimitives[key];
                try {
                    if (item && item.primitive) App.viewer.scene.primitives.remove(item.primitive);
                    else if (item) App.viewer.scene.primitives.remove(item);
                } catch (e) {}
            });
        }
        App._orbitPrimitives = {};
        App._orbitRingsPreCreated = false;
        if (typeof App.clearSgp4WorkerSatellites === "function") App.clearSgp4WorkerSatellites();

        if (App._satPoints && typeof App._satPoints.removeAll === "function") {
            App._satPoints.removeAll();
        }
        App._satData = {};
        App.selectedTargetId = null;
        if (typeof App.updateSatTypeList === "function") App.updateSatTypeList();
        if (typeof App.updateConstellationList === "function") App.updateConstellationList();
        var scbTotal = document.getElementById("scbTotal");
        var scbActive = document.getElementById("scbActive");
        if (scbTotal) scbTotal.textContent = "0";
        if (scbActive) scbActive.textContent = "0";
    }

    function prepareTarget(t) {
        if (!t) return t;
        if (t.noradId != null && t.id == null) t.id = t.noradId;
        if (t.deviceType == null) t.deviceType = 2;
        if (t.typeIdx == null) t.typeIdx = 2;

        if (t.sgp4Elements && App.SGP4 && typeof App.SGP4.init === "function") {
            try {
                var rec = {};
                App.SGP4.init(rec, t.sgp4Elements);
                if (!rec.error) t._sgp4 = rec;
            } catch (e) {
                console.warn("[KeepTrack] SGP4 init failed", t.id || t.noradId, e.message);
            }
        }
        return t;
    }

    function ensureSgp4Motion() {
        if (typeof App.setSatMotionEnabled === "function") {
            App.setSatMotionEnabled(true);
            return;
        }
        if (typeof App.toggleSatMotion === "function") {
            var isOn = (typeof App._isSatMotionOn === "function") ? App._isSatMotionOn() : false;
            if (!isOn) App.toggleSatMotion();
        }
    }
    function feed(batch) {
        _queue.push(batch);
        pump();
    }

    function pump() {
        if (_renderBusy || _queue.length === 0) return;
        _renderBusy = true;
        var batch = _queue.shift();
        try {
            if (typeof App.handleTargetData === "function") {
                App.handleTargetData(batch);
            }
        } finally {
            batch = null;
            setTimeout(function () {
                _renderBusy = false;
                pump();
            }, RENDER_BATCH_DELAY);
        }
    }

    App.fetchKeepTrackRealtime = function () {
        App._pauseOmmData = true;
        App._useKeepTrackRealtime = true;
        _queue = [];
        _loaded = 0;
        _total = 0;
        clearRealtimeTargets();
        setButtonState("获取中", true);
        if (typeof App.showToast === "function") App.showToast("正在请求 KeepTrack 实时卫星数据...", "info");

        fetch("/api/keeptrack/fetch", { method: "POST" })
            .then(function (r) { return r.json().catch(function () { return {}; }).then(function (body) { return { ok: r.ok, status: r.status, body: body }; }); })
            .then(function (res) {
                if (!res.ok && res.status !== 202) throw new Error(res.body.error || res.body.message || ("HTTP " + res.status));
                if (typeof App.showToast === "function") App.showToast("后端已开始获取实时数据，卫星将分批显示", "success");
            })
            .catch(function (err) {
                setButtonState("获取实时数据", false);
                if (typeof App.showToast === "function") App.showToast("KeepTrack 请求失败: " + err.message, "error");
            });
    };

    App.handleKeepTrackMessage = function (msg) {
        if (!msg || !msg.action) return false;

        if (msg.action === "keepTrackStatus") {
            if (msg.status === "requesting") setButtonState("获取中", true);
            if (msg.status === "csvReady") {
                _total = msg.total || 0;
                setButtonState("载入 0/" + _total, true);
            }
            if (msg.status === "error") {
                setButtonState("获取实时数据", false);
                if (typeof App.showToast === "function") App.showToast("KeepTrack 错误: " + (msg.message || "unknown"), "error");
            }
            return true;
        }

        if (msg.action === "keepTrackBatch") {
            App._pauseOmmData = true;
            App._useKeepTrackRealtime = true;
            var targets = Array.isArray(msg.targets) ? msg.targets : [];
            var prepared = [];
            for (var i = 0; i < targets.length; i++) prepared.push(prepareTarget(targets[i]));
            _loaded += prepared.length;
            _total = msg.total || _total || _loaded;
            feed(prepared);
            if (prepared.length > 0) ensureSgp4Motion();
            setButtonState("载入 " + _loaded + "/" + _total, true);
            return true;
        }

        if (msg.action === "keepTrackFinished") {
            ensureSgp4Motion();
            setButtonState("获取实时数据", false);
            if (typeof App.showToast === "function") {
                App.showToast("KeepTrack 实时数据载入完成: " + (msg.total || _loaded) + " 颗", "success");
            }
            return true;
        }

        return false;
    };
})();
