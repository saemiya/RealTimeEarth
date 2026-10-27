/* ========================================
   targetPlot.js — 卫星点云渲染 (PointPrimitiveCollection) + Entity管理

   架构：
     App._satData[id]   — 卫星元数据（位置/颜色/类型/SGP4）
     App._satPoints      — GPU 实例化点云 (Cesium.PointPrimitiveCollection)
     App.targetEntities[id] — 仅选中的卫星 Entity（模型+轨道+波束）
     App._sgp4Worker     — Web Worker：异步 SGP4 传播 + 轨道环计算

   性能：
     - SGP4 传播在 Worker 线程 → 主线程零阻塞
     - 4 万卫星点 = 1 个 draw call，60fps
     - 轨道环合并为单个顶点缓冲区 → 1 个 draw call/类型
   ======================================== */

var App = window.App || {};

(function () {
    'use strict';

    // ============================================================
    //  卫星点云（GPU 实例化，替代 Entity API）
    // ============================================================
    App._satData = {};       // { id: { pos:Cartesian3, color, _satType, _targetData, _sgp4, lastSeen } }
    App._satPoints = null;   // Cesium.PointPrimitiveCollection
    App._orbitPrimitives = {}; // { satType: Cesium.Primitive } — 每类型 1 个合并 Primitive，替代 N 个 Entity

    // ============================================================
    //  颜色表
    // ============================================================
    App.TARGET_COLORS = [
        Cesium.Color.fromCssColorString("#FF4444"),
        Cesium.Color.fromCssColorString("#4488FF"),
        Cesium.Color.fromCssColorString("#44FF44"),
        Cesium.Color.fromCssColorString("#FFAA00"),
    ];
    App.SAT_TYPE_COLORS = {};
    App._satTypeColorIndex = 0;
    App.SAT_TYPE_PALETTE = [
        Cesium.Color.fromCssColorString("#FF4444"),
        Cesium.Color.fromCssColorString("#4488FF"),
        Cesium.Color.fromCssColorString("#44FF44"),
        Cesium.Color.fromCssColorString("#FFAA00"),
        Cesium.Color.fromCssColorString("#FF44FF"),
        Cesium.Color.fromCssColorString("#44FFFF"),
        Cesium.Color.fromCssColorString("#FFFF44"),
        Cesium.Color.fromCssColorString("#FF8844"),
    ];

    function getSatTypeColor(satType) {
        if (!App.SAT_TYPE_COLORS[satType]) {
            App.SAT_TYPE_COLORS[satType] = App.SAT_TYPE_PALETTE[App._satTypeColorIndex % App.SAT_TYPE_PALETTE.length];
            App._satTypeColorIndex++;
        }
        return App.SAT_TYPE_COLORS[satType];
    }

    // ============================================================
    //  显示常量
    // ============================================================
    var SATELLITE_MODEL_ALTITUDE_THRESHOLD = 500000;
    App._upgradedSatelliteId = null;
    App._upgradeCooldown = 0;
    var _cameraListenerInstalled = false;
    App._beamEnabled = true;
    var GM = 398600.4418;
    var EARTH_R = 6371.0;

    var SAT_POINT_BASE_SIZE = 2.3;
    var SAT_POINT_PULSE_SIZE = 0.45;
    var SAT_POINT_ALPHA = 0.94;
    var SAT_POINT_GLOW_WIDTH = 0.65;
    var SAT_POINT_GLOW_ALPHA = 0.55;
    var SAT_POINT_PULSE_SPEED = 0.0034;
    var SAT_POINT_PULSE_INTERVAL_MS = 110;
    var _satPointPulseInstalled = false;
    var _satPointPulseLast = 0;

    function getSatPointPulsePhase(id) {
        var str = String(id == null ? "" : id);
        var hash = 0;
        for (var i = 0; i < str.length; i++) {
            hash = ((hash << 5) - hash + str.charCodeAt(i)) | 0;
        }
        return (Math.abs(hash) % 997) / 997 * Math.PI * 2;
    }

    function styleSatPoint(point, color, id) {
        if (!point) return;
        var base = color || Cesium.Color.CYAN;
        point.color = base.withAlpha(SAT_POINT_ALPHA);
        point.pixelSize = SAT_POINT_BASE_SIZE;
        point.outlineColor = base.withAlpha(SAT_POINT_GLOW_ALPHA);
        point.outlineWidth = SAT_POINT_GLOW_WIDTH;
        point.disableDepthTestDistance = 0;
        point.scaleByDistance = new Cesium.NearFarScalar(1.0e6, 1.1, 3.2e7, 0.82);
        point.translucencyByDistance = new Cesium.NearFarScalar(1.0e6, 1.0, 3.2e7, 0.82);
        point._pulsePhase = getSatPointPulsePhase(id);
    }

    function installSatPointPulse() {
        if (_satPointPulseInstalled || !App.viewer || !App.viewer.scene) return;
        _satPointPulseInstalled = true;
        App.viewer.scene.preRender.addEventListener(function () {
            var now = Date.now();
            if (now - _satPointPulseLast < SAT_POINT_PULSE_INTERVAL_MS) return;
            _satPointPulseLast = now;
            var data = App._satData || {};
            for (var id in data) {
                if (!Object.prototype.hasOwnProperty.call(data, id)) continue;
                var sd = data[id];
                var point = sd && (sd.point || sd._point);
                if (!point || point.show === false) continue;
                var base = sd.color || Cesium.Color.CYAN;
                var pulse = 0.5 + 0.5 * Math.sin(now * SAT_POINT_PULSE_SPEED + (point._pulsePhase || 0));
                point.pixelSize = SAT_POINT_BASE_SIZE + pulse * SAT_POINT_PULSE_SIZE;
                point.color = base.withAlpha(SAT_POINT_ALPHA * (0.86 + pulse * 0.14));
                point.outlineColor = base.withAlpha(SAT_POINT_GLOW_ALPHA * (0.7 + pulse * 0.3));
                point.outlineWidth = SAT_POINT_GLOW_WIDTH + pulse * 0.28;
            }
            if (App.viewer.scene.requestRender) App.viewer.scene.requestRender();
        });
    }

    // ★ 大规模数据安全限制
    var MAX_ORBITS_PER_PRIMITIVE = 2000;   // 单个合并 Primitive 最多渲染的轨道环数
    var MAX_SATELLITES_FOR_ORBIT = 5000;   // 超过此数量的类型：禁止轨道环，仅点云
    var MAX_SGP4_UPDATES = 10000;          // 每轮 SGP4 更新的最大卫星数（远距离跳过）

    // ★ SGP4 Web Worker：轨道传播在后台线程，不阻塞 UI
    var _sgp4Worker = null;
    var _workerReady = false;
    var _pendingAddToWorker = [];  // 等待 worker 就绪时暂存
    var _workerOrbitCallbacks = {}; // requestId → callback
    var _workerPassCallbacks = {};  // requestId → { resolve, reject, timer }

    function getSgp4Worker() {
        if (_sgp4Worker) return _sgp4Worker;
        try {
            _sgp4Worker = new Worker('/js/sgp4Worker.js');
            _sgp4Worker.onmessage = function (e) {
                var msg = e.data;
                switch (msg.type) {
                    case 'positions':
                        applyWorkerPositions(msg.updates);
                        break;
                    case 'orbitData':
                        var cb = _workerOrbitCallbacks[msg.requestId];
                        if (cb) { cb(msg.data); delete _workerOrbitCallbacks[msg.requestId]; }
                        break;
                    case 'passPrediction':
                        var passRequest = _workerPassCallbacks[msg.requestId];
                        if (passRequest) {
                            clearTimeout(passRequest.timer);
                            delete _workerPassCallbacks[msg.requestId];
                            passRequest.resolve({
                                passes: Array.isArray(msg.passes) ? msg.passes : [],
                                scannedCount: msg.scannedCount || 0
                            });
                        }
                        break;
                    case 'stats':
                        // 诊断用，静默忽略
                        break;
                }
            };
            _sgp4Worker.onerror = function (err) {
                console.warn("[Worker] SGP4 Worker 异常:", err.message);
                // 降级：worker 失败时回退到主线程计算
                _sgp4Worker = null;
                _workerReady = false;
            };
            // 发送积压的卫星数据
            _workerReady = true;
            if (_pendingAddToWorker.length > 0) {
                _sgp4Worker.postMessage({ type: 'add', satellites: _pendingAddToWorker });
                _pendingAddToWorker = [];
            }
            console.log("[Worker] SGP4 Web Worker 已启动");
        } catch (e) {
            console.warn("[Worker] 无法创建 Web Worker, 回退到主线程模式:", e.message);
            _sgp4Worker = null;
            _workerReady = false;
        }
        return _sgp4Worker;
    }

    /** 将卫星 SGP4 数据发送至 Worker */
    function sendSatellitesToWorker(list) {
        if (!list || list.length === 0) return;
        var worker = getSgp4Worker();
        if (worker && _workerReady) {
            worker.postMessage({ type: 'add', satellites: list });
        } else {
            // Worker 尚未就绪，暂存
            _pendingAddToWorker.push.apply(_pendingAddToWorker, list);
        }
    }

    function collectWorkerSatelliteRecords() {
        var records = [];
        var ids = Object.keys(App._satData || {});
        for (var i = 0; i < ids.length; i++) {
            var sd = App._satData[ids[i]];
            if (sd && sd._sgp4 && !sd._sgp4.error) {
                records.push({ id: parseInt(ids[i], 10), sgp4rec: sd._sgp4 });
            }
        }
        return records;
    }

    App.clearSgp4WorkerSatellites = function () {
        _pendingAddToWorker = [];
        if (_sgp4Worker && _workerReady) _sgp4Worker.postMessage({ type: 'clear' });
    };

    App.predictSatellitePasses = function (options) {
        options = options || {};
        if (!App._satData || Object.keys(App._satData).length === 0) {
            return Promise.reject(new Error('当前还没有 KeepTrack 卫星数据'));
        }

        var workerWasMissing = !_sgp4Worker;
        var worker = getSgp4Worker();
        if (!worker || !_workerReady) {
            return Promise.reject(new Error('SGP4 预测模块尚未就绪'));
        }
        if (workerWasMissing) {
            var records = collectWorkerSatelliteRecords();
            if (records.length === 0) return Promise.reject(new Error('当前卫星缺少可用的 SGP4 轨道数据'));
            worker.postMessage({ type: 'add', satellites: records });
        }

        var startUnixSeconds = Date.now() / 1000;
        if (App.viewer && App.viewer.clock && window.Cesium) {
            startUnixSeconds = Cesium.JulianDate.toDate(App.viewer.clock.currentTime).getTime() / 1000;
        }

        var requestId = 'pass_' + Date.now() + '_' + Math.floor(Math.random() * 1000000);
        return new Promise(function (resolve, reject) {
            var timer = setTimeout(function () {
                delete _workerPassCallbacks[requestId];
                reject(new Error('卫星过境预测超时'));
            }, 30000);
            _workerPassCallbacks[requestId] = { resolve: resolve, reject: reject, timer: timer };
            worker.postMessage({
                type: 'predictPasses',
                requestId: requestId,
                startUnixSeconds: startUnixSeconds,
                durationSeconds: Math.max(900, Number(options.durationHours || 3) * 3600),
                targetLat: Number(options.lat),
                targetLng: Number(options.lng),
                radiusKm: Number(options.radiusKm || 300),
                maxResults: Number(options.maxResults || 30)
            });
        });
    };

    function computeSgp4Cartesian(t) {
        if (!t || !t._sgp4 || !App.SGP4 || typeof App.SGP4.propagate !== "function") return null;
        if (!App.viewer || !App.viewer.clock || !window.Cesium) return null;
        try {
            var nowDate = Cesium.JulianDate.toDate(App.viewer.clock.currentTime);
            var jd = (nowDate.getTime() / 86400000) + 2440587.5;
            var epoch1950 = 2433281.5;
            var tsinceBase = (jd - epoch1950) * 1440;
            var tsince = tsinceBase - (t._sgp4.epoch || 0);
            var eci = App.SGP4.propagate(t._sgp4, tsince);
            if (!eci) return null;
            var jd2000 = 2451545.0;
            var gmst = Cesium.Math.toRadians((280.4606 + 360.9856123 * (jd - jd2000)) % 360);
            var cg = Math.cos(gmst);
            var sg = Math.sin(gmst);
            var x = eci.x * cg + eci.y * sg;
            var y = -eci.x * sg + eci.y * cg;
            return new Cesium.Cartesian3(x * 1000, y * 1000, eci.z * 1000);
        } catch (e) {
            return null;
        }
    }
    /** 将点云卫星的最新位置同步给选中/升级后的 Entity，供模型、波束和轨道使用 */
    function syncSatelliteEntityPosition(id, pos, time) {
        if (!Cesium.defined(pos) || !App.targetEntities) return;
        var rec = App.targetEntities[id];
        if (!rec || !rec.positionProperty) return;
        var sampleTime = time || (App.viewer && App.viewer.clock ? App.viewer.clock.currentTime : Cesium.JulianDate.now());
        rec.positionProperty.addSample(sampleTime, pos);
        rec.lastSeen = Date.now();
        updateStableSatelliteFollow(id, pos);
    }

    function installStableFollowSmoother() {
        if (App._stableFollowSmoothInstalled || !App.viewer || !App.viewer.scene) return;
        App._stableFollowSmoothInstalled = true;
        App.viewer.scene.preRender.addEventListener(function () {
            if (!App._stableFollowEnabled || !App._followTargetCameraPosition || !App.viewer || !App.viewer.camera) return;

            var camera = App.viewer.camera;
            var next = Cesium.Cartesian3.lerp(
                camera.position,
                App._followTargetCameraPosition,
                0.18,
                new Cesium.Cartesian3()
            );
            var delta = Cesium.Cartesian3.subtract(next, camera.position, new Cesium.Cartesian3());
            if (Cesium.Cartesian3.magnitude(delta) < 0.02) return;

            camera.position = next;
            if (App.viewer.scene.requestRender) App.viewer.scene.requestRender();
        });
    }

    function updateStableSatelliteFollow(id, pos) {
        if (!App.viewer || !App.viewer.camera || !Cesium.defined(pos)) return;
        if (!App._stableFollowEnabled || App.selectedTargetId == null || String(App.selectedTargetId) !== String(id)) return;
        if (!App._followCameraOffset) return;

        App._followTargetCameraPosition = Cesium.Cartesian3.add(
            pos,
            App._followCameraOffset,
            App._followTargetCameraPosition || new Cesium.Cartesian3()
        );
        installStableFollowSmoother();
        if (App.viewer.scene && App.viewer.scene.requestRender) App.viewer.scene.requestRender();
    }

    /** 将 Worker 返回的 ECEF 位置应用到点云 */
    function applyWorkerPositions(updates) {
        if (!updates || updates.length === 0) return;
        var now = Date.now();
        var sampleTime = App.viewer && App.viewer.clock ? App.viewer.clock.currentTime : Cesium.JulianDate.now();
        for (var i = 0; i < updates.length; i++) {
            var u = updates[i];
            var sd = App._satData[u.id];
            if (!sd || !sd.point) continue;
            // ECEF km → Cartesian3 (Cesium 单位: m)
            var cart = new Cesium.Cartesian3(u.x * 1000, u.y * 1000, u.z * 1000);
            sd.point.position = cart;
            sd.pos = cart;
            sd.lastSeen = now;
            syncSatelliteEntityPosition(u.id, cart, sampleTime);
        }
    }

    // ============================================================
    //  Entity 注册表（仅非卫星 + 选中卫星用）
    // ============================================================
    App.targetEntities = {};

    // ============================================================
    //  初始化点云
    // ============================================================
    function initSatPoints() {
        if (App._satPoints) {
            installSatPointPulse();
            return;
        }
        App._satPoints = new Cesium.PointPrimitiveCollection();
        App._satPoints.show = true;
        App.viewer.scene.primitives.add(App._satPoints);
        installSatPointPulse();
    }

    // ============================================================
    //  卫星点：添加 / 更新
    // ============================================================
    function upsertSatPoint(t) {
        var id = t.id || t.noradId;
        var pos = computeSgp4Cartesian(t);
        if (!pos && t.semiMajorAxis && t.eccentricity != null && t.inclination != null) {
            pos = computeSatEcef(t);
        }
        if (!pos) {
            var lng = parseFloat(t.lng);
            var lat = parseFloat(t.lat);
            var alt = (t.alt ? parseFloat(t.alt) : 0) * 1000;
            if (isNaN(lng) || isNaN(lat) || alt > 1e8) return;
            pos = Cesium.Cartesian3.fromDegrees(lng, lat, alt);
        }
        var satType = t.type || t.missionPurpose || t.constellation || "未分类";
        var color = getSatTypeColor(satType);

        var existing = App._satData[id];
        var existingPoint = existing && (existing.point || existing._point);
        if (existingPoint) {
            existingPoint.position = pos;
            styleSatPoint(existingPoint, color, id);
            existing.point = existingPoint;
            existing._point = existingPoint;
            existing.pos = pos;
            existing.color = color;
            existing.lastSeen = Date.now();
            existing._targetData = t;
            existing._satType = satType;
            if (t._sgp4 && !t._sgp4.error) existing._sgp4 = t._sgp4;
            syncSatelliteEntityPosition(id, pos);
        } else {
            var point = App._satPoints.add({
                position: pos,
                color: color.withAlpha(SAT_POINT_ALPHA),
                pixelSize: SAT_POINT_BASE_SIZE,
                outlineColor: color.withAlpha(SAT_POINT_GLOW_ALPHA),
                outlineWidth: SAT_POINT_GLOW_WIDTH,
                disableDepthTestDistance: 0,
                scaleByDistance: new Cesium.NearFarScalar(1.0e6, 1.1, 3.2e7, 0.82),
                translucencyByDistance: new Cesium.NearFarScalar(1.0e6, 1.0, 3.2e7, 0.82),
                id: id
            });
            styleSatPoint(point, color, id);
            App._satData[id] = {
                point: point,
                _point: point,
                pos: pos,
                color: color,
                _satType: satType,
                _targetData: t,
                _sgp4: (t._sgp4 && !t._sgp4.error) ? t._sgp4 : null,
                lastSeen: Date.now()
            };

            // ★ 有 SGP4 数据的卫星 → 发送至 Worker 进行异步传播
            if (t._sgp4 && !t._sgp4.error) {
                sendSatellitesToWorker([{ id: id, sgp4rec: t._sgp4 }]);
            }
        }
    }

    // ============================================================
    //  getOrCreateEntity — 仅非卫星目标使用 Entity API
    // ============================================================
    function getOrCreateEntity(target) {
        var tid = target.id || target.noradId;
        if (App.targetEntities[tid]) return App.targetEntities[tid];

        var color = App.TARGET_COLORS[(tid - 1) % App.TARGET_COLORS.length];
        var lng = parseFloat(target.lng);
        var lat = parseFloat(target.lat);
        var altM = (target.alt ? parseFloat(target.alt) : 0) * 1000;
        var dtype = (target.deviceType != null) ? target.deviceType : target.typeIdx;
        var isPlane = (dtype === 0);
        var isShip = (dtype === 1);
        var isSat = (dtype === 2);

        // ── 卫星：走点云，不创建 Entity ──
        if (isSat) {
            upsertSatPoint(target);
            return null; // 无 Entity
        }

        // ── 飞机 / 舰船 / 地面目标：创建 Entity ──
        var positionProperty = null;
        var entityOpts;

        if (isPlane || isShip) {
            positionProperty = new Cesium.SampledPositionProperty();
            positionProperty.forwardExtrapolationType = Cesium.ExtrapolationType.EXTRAPOLATE;
            positionProperty.addSample(Cesium.JulianDate.now(), Cesium.Cartesian3.fromDegrees(lng, lat, altM));
            var velOrient = new Cesium.VelocityOrientationProperty(positionProperty);
            var modelOffset = isPlane
                ? Cesium.Quaternion.fromAxisAngle(Cesium.Cartesian3.UNIT_Y, Cesium.Math.toRadians(180))
                : Cesium.Quaternion.fromAxisAngle(Cesium.Cartesian3.UNIT_Z, Cesium.Math.toRadians(90));
            var prefix = isPlane ? "plane-" : "ship-";
            var modelUri = isPlane ? "/models/plane/scene.gltf" : "/models/warShip/scene.gltf";
            var modelScale = isPlane ? 15.0 : 2.7;
            var minPx = isPlane ? 32 : 28;
            entityOpts = {
                id: prefix + tid, name: target.name, position: positionProperty,
                orientation: new Cesium.CallbackProperty(function (time, result) {
                    var base = velOrient.getValue(time, result);
                    return Cesium.defined(base) ? Cesium.Quaternion.multiply(base, modelOffset, result) : base;
                }, false),
                model: { uri: modelUri, scale: modelScale, minimumPixelSize: minPx },
                path: { leadTime: 0, trailTime: 86400, resolution: 2, material: color, width: 2 },
                label: { text: target.name, font: "12px sans-serif", fillColor: color,
                         outlineColor: Cesium.Color.BLACK, outlineWidth: 2, style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                         verticalOrigin: Cesium.VerticalOrigin.BOTTOM, pixelOffset: new Cesium.Cartesian2(0, -36),
                         showBackground: true, backgroundColor: Cesium.Color.BLACK.withAlpha(0.6) },
                description: target.name
            };
        } else {
            entityOpts = {
                id: "target-" + tid, name: target.name,
                position: Cesium.Cartesian3.fromDegrees(lng, lat, 0),
                ellipse: { semiMinorAxis: 20000, semiMajorAxis: 20000, height: 0,
                           material: color.withAlpha(0.25), outline: true, outlineColor: color, outlineWidth: 2 },
                label: { text: target.name, font: "13px sans-serif", fillColor: color,
                         outlineColor: Cesium.Color.BLACK, outlineWidth: 2, style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                         verticalOrigin: Cesium.VerticalOrigin.BOTTOM, pixelOffset: new Cesium.Cartesian2(0, -20),
                         showBackground: true, backgroundColor: Cesium.Color.BLACK.withAlpha(0.6) },
                description: target.name
            };
        }

        var entity = App.viewer.entities.add(entityOpts);
        var record = { entity: entity, positionProperty: positionProperty, typeIdx: dtype, lastSeen: Date.now() };
        App.targetEntities[tid] = record;
        return record;
    }

    function updateEntityPosition(data, target) {
        var lng = parseFloat(target.lng);
        var lat = parseFloat(target.lat);
        var altM = (target.alt ? parseFloat(target.alt) : 0) * 1000;
        if (data.positionProperty) {
            if (data.positionProperty.forwardExtrapolationType !== Cesium.ExtrapolationType.EXTRAPOLATE)
                data.positionProperty.forwardExtrapolationType = Cesium.ExtrapolationType.EXTRAPOLATE;
            data.positionProperty.addSample(Cesium.JulianDate.now(), Cesium.Cartesian3.fromDegrees(lng, lat, altM));
        } else {
            data.entity.position = Cesium.Cartesian3.fromDegrees(lng, lat, altM);
        }
        data.lastSeen = Date.now();
        if (data._freezeTimer) clearTimeout(data._freezeTimer);
        data._freezeTimer = setTimeout(function () {
            if (data.positionProperty) data.positionProperty.forwardExtrapolationType = Cesium.ExtrapolationType.HOLD;
            data._freezeTimer = null;
        }, 5000);
    }

    // ============================================================
    //  handleTargetData — 卫星走点云 / 其他走 Entity
    // ============================================================
    App.handleTargetData = function (targets) {
        var now = Date.now();
        if (!App._satPoints) initSatPoints();

        var viewer = App.viewer;
        if (viewer && viewer.entities) viewer.entities.suspendEvents();

        try {
            targets.forEach(function (t) {
                if (t.noradId != null && t.id == null) t.id = t.noradId;
                var dtype = (t.deviceType != null) ? t.deviceType : t.typeIdx;
                if (dtype === 2) {
                    upsertSatPoint(t);
                } else {
                    var data = getOrCreateEntity(t);
                    if (data) updateEntityPosition(data, t);
                }
            });
        } finally {
            if (viewer && viewer.entities) viewer.entities.resumeEvents();
        }

        // 更新类型列表 + 统计
        if (typeof App.updateSatTypeList === "function") App.updateSatTypeList();
        if (typeof App.updateConstellationList === "function") App.updateConstellationList();

        // ── 首次收到卫星数据后，后台预创建轨道环（show=false，之后切换只显隐）──
        if (!App._orbitRingsPreCreated && Object.keys(App._satData).length > 0) {
            App._orbitRingsPreCreated = true;
            setTimeout(function () { App.preCreateOrbitRings(); }, 500);
        }
        var scbTotal = document.getElementById("scbTotal");
        var scbActive = document.getElementById("scbActive");
        var satCount = Object.keys(App._satData).length;
        if (scbTotal) scbTotal.textContent = satCount;
        if (scbActive) {
            var act = 0;
            var ids = Object.keys(App._satData);
            for (var i = 0; i < ids.length; i++) {
                if ((now - App._satData[ids[i]].lastSeen) < 30000) act++;
            }
            scbActive.textContent = act;
        }

        // 卫星移动 → 稳定偏移跟随。只平移相机位置，不重算姿态，避免视角跳动。
        if (App.selectedTargetId != null && App._stableFollowEnabled && App._followCameraOffset) {
            var sd = App._satData[App.selectedTargetId];
            if (sd && sd.pos) updateStableSatelliteFollow(App.selectedTargetId, sd.pos);
        } else {
            App._followLastSatPos = null;
        }
    };

    // ============================================================
    //  预创建轨道环 Primitive（按类型分组，后台分批构建）
    //  每个类型 → 1 个合并 Primitive（show=false），切换时瞬间显隐
    //
    //  内存控制：
    //   - 类型间延迟 400ms，给 GC 足够时间回收上一批的中间对象
    //   - 全局轨道环总数不超过 MAX_TOTAL_ORBITS（防止多类型累计 OOM）
    //   - 每批构建后主动触发 GC hint
    // ============================================================
    var _preCreateTimer = null;
    var PRE_TYPE_BATCH_DELAY = 150;  // 每个类型间隔 150ms，平衡速度与 GC 回收
    var MAX_TOTAL_ORBITS = 5000;     // 全局轨道环总数上限（所有类型合计）

    App.preCreateOrbitRings = function () {
        if (_preCreateTimer) { clearTimeout(_preCreateTimer); _preCreateTimer = null; }

        // 收集所有类型
        var typeSet = {};
        var ids = Object.keys(App._satData || {});
        for (var i = 0; i < ids.length; i++) {
            var sd = App._satData[ids[i]];
            if (sd) {
                var td = sd._targetData;
                if (td && td.semiMajorAxis && td.eccentricity != null) {
                    var st = sd._satType || "未分类";
                    typeSet[st] = (typeSet[st] || 0) + 1;
                }
            }
        }

        var types = Object.keys(typeSet);
        if (types.length === 0) {
            console.log("[Orbit] 预创建：无可用轨道数据");
            return;
        }

        // ★ 按卫星数排序，优先构建小星座（避免大星座先占满内存限额）
        types.sort(function (a, b) { return (typeSet[a] || 0) - (typeSet[b] || 0); });

        console.log("[Orbit] 预创建开始：" + types.length + " 种类型, 卫星总数 " + ids.length
            + ", 全局轨道上限 " + MAX_TOTAL_ORBITS);

        var totalBuilt = 0;
        var index = 0;
        function buildNextType() {
            if (index >= types.length || totalBuilt >= MAX_TOTAL_ORBITS) {
                _preCreateTimer = null;
                if (totalBuilt >= MAX_TOTAL_ORBITS) {
                    console.warn("[Orbit] 已达到全局轨道上限 " + MAX_TOTAL_ORBITS
                        + ", 已跳过剩余 " + (types.length - index) + " 种类型");
                }
                console.log("[Orbit] 预创建完成：" + totalBuilt + " 条轨道环就绪（"
                    + Math.min(index, types.length) + "/" + types.length + " 种类型）");
                // ★ 结束后强制触发 GC（如果浏览器支持）
                if (typeof gc === 'function') { setTimeout(function () { gc(); }, 500); }
                return;
            }
            var satType = types[index];
            try {
                buildOrbitPrimitiveForType(satType);
                var prim = App._orbitPrimitives[satType];
                if (prim && prim._orbitCount) totalBuilt += prim._orbitCount;
            } catch (e) {
                console.warn("[Orbit] 预创建类型 '" + satType + "' 失败:", e);
            }
            index++;
            // ★ GC hint：每 3 个类型后多给 200ms
            var delay = (index % 3 === 0) ? PRE_TYPE_BATCH_DELAY + 100 : PRE_TYPE_BATCH_DELAY;
            _preCreateTimer = setTimeout(buildNextType, delay);
        }

        _preCreateTimer = setTimeout(buildNextType, 50);
    };

    // ============================================================
    //  Entity 升级/降级（双击卫星时创建/销毁 Entity）
    // ============================================================

    // ---- 创建选中卫星的 Entity ----
    function createSatEntity(id) {
        var sd = App._satData[id];
        if (!sd) return null;
        var td = sd._targetData || {};
        var color = sd.color || getSatTypeColor(sd._satType || "未分类");

        var pp = new Cesium.SampledPositionProperty();
        pp.forwardExtrapolationType = Cesium.ExtrapolationType.EXTRAPOLATE;
        pp.addSample(Cesium.JulianDate.now(), sd.pos);

        var entity = App.viewer.entities.add({
            id: "sat-" + id,
            name: td.name || td.alias || ("NORAD-" + id),
            position: pp,
            description: td.name || ""
        });
        var record = {
            entity: entity,
            positionProperty: pp,
            typeIdx: 2,
            lastSeen: Date.now(),
            _satType: sd._satType || "未分类",
            _targetData: td,
            _isModelMode: false,
            _sgp4: sd._sgp4
        };
        App.targetEntities[id] = record;
        return record;
    }

    // ★ 暴露给 targetManager.js 用于销毁后重建
    App._buildOrbitPrimitiveForType = buildOrbitPrimitiveForType;

    function beginStableSatelliteFollow(record, id) {
        if (!App.viewer || !record || !record.entity) return;
        if (App.selectedTargetId == null || String(App.selectedTargetId) !== String(id)) return;

        var sd = App._satData && App._satData[id];
        var satPos = sd && sd.pos;
        if (!Cesium.defined(satPos) && record.positionProperty) {
            satPos = record.positionProperty.getValue(App.viewer.clock.currentTime);
        }
        if (!Cesium.defined(satPos)) return;

        App._stableFollowEnabled = true;
        App._followCameraOffset = Cesium.Cartesian3.subtract(
            App.viewer.camera.position,
            satPos,
            new Cesium.Cartesian3()
        );
        App._followTargetCameraPosition = Cesium.Cartesian3.clone(App.viewer.camera.position);
        App._followLastSatPos = Cesium.Cartesian3.clone(satPos);
        installStableFollowSmoother();
        if (App.viewer.scene && App.viewer.scene.requestRender) App.viewer.scene.requestRender();
    }

    App.upgradeSatelliteToModel = function (id) {
        var record = App.targetEntities[id];
        if (!record && App._satData[id]) record = createSatEntity(id);
        if (!record) return;
        if (record._isModelMode) { beginStableSatelliteFollow(record, id); return; }
        if (App._upgradedSatelliteId !== null && App._upgradedSatelliteId !== id) {
            App.downgradeSatelliteToPoint(App._upgradedSatelliteId);
        }

        var entity = record.entity;
        var satType = record._satType || "未分类";
        var satColor = getSatTypeColor(satType);

        // 3D 模型
        var satOrient = new Cesium.VelocityOrientationProperty(record.positionProperty);
        var initRot = Cesium.Quaternion.fromAxisAngle(Cesium.Cartesian3.UNIT_Y, Cesium.Math.toRadians(180));
        entity.orientation = new Cesium.CallbackProperty(function (time, result) {
            var velQ = satOrient.getValue(time, result);
            return Cesium.defined(velQ) ? Cesium.Quaternion.multiply(initRot, velQ, new Cesium.Quaternion()) : initRot;
        }, false);
        entity.model = { uri: "/models/satellite.glb", scale: 4.0, minimumPixelSize: 80 };
        entity.description = tdToString(record._targetData);

        // 轨道环：如果已有预创建的，直接复用并提升到高分辨率；否则新建
        var td = record._targetData;
        if (td && td.semiMajorAxis && td.eccentricity != null && td.inclination != null) {
            var sd = App._satData[id];
            if (sd && sd._orbitLine) {
                // 复用预创建轨道环 → 移除旧的低分辨率实体
                try { App.viewer.entities.remove(sd._orbitLine); } catch (e) {}
                sd._orbitLine = null;
            }
            if (!record._orbitLine) {
                addOrbitRing(record, td, satColor, false);  // 高分辨率 72 步
            } else {
                record._orbitLine.show = true;
            }
        }

        record._isModelMode = true;
        App._upgradedSatelliteId = id;
        App._upgradeCooldown = Date.now();

        // 波束
        var typeCfg = App.satTypeVisibility && App.satTypeVisibility[satType];
        var beamAllowed = App._beamEnabled !== false;
        if (beamAllowed) {
            if (td && td.BeamFlag === 1) {
                updateBeamForSatellite(td, record);
            } else {
                var ppVal = record.positionProperty ? record.positionProperty.getValue(App.viewer.clock.currentTime) : null;
                var satAltM = Cesium.defined(ppVal) ? Cesium.Cartographic.fromCartesian(ppVal).height : 400000;
                updateBeamForSatellite({
                    id: id, deviceType: 2, BeamFlag: 1, azimuth: 0, elevation: -90,
                    horizontalBeamWidth: 8, verticalBeamWidth: 8,
                    range: satAltM + 100000, nearRange: 1000, enableScan: 0
                }, record);
            }
            if (record._beamPrim && !record._beamPrim.isDestroyed()) {
                record._beamPrim.show = true;
            }
        }

        installCameraAltitudeListener();
        beginStableSatelliteFollow(record, id);
    };

    App.downgradeSatelliteToPoint = function (id) {
        var record = App.targetEntities[id];
        if (!record || !record._isModelMode) return;
        if (App.selectedTargetId != null && String(App.selectedTargetId) === String(id)) {
            App._stableFollowEnabled = false;
            App._followCameraOffset = null;
            App._followTargetCameraPosition = null;
            App._followLastSatPos = null;
        }
        removeBeamPrimitive(record);
        removeOrbitRing(record);
        App.viewer.entities.remove(record.entity);
        delete App.targetEntities[id];
        if (App._upgradedSatelliteId === id) App._upgradedSatelliteId = null;
    };

    // ============================================================
    //  轨道环 / 波束 / 辅助函数
    // ============================================================
    App.addOrbitRingToRecord = function (record, td, color, lowRes) {
        addOrbitRing(record, td, color, lowRes);
    };

    // 导出供 targetManager 悬浮轨道使用
    App._computeOrbitPositions = computeOrbitPositions;
    App._removeOrbitEntity = function (entity) {
        if (entity && App.viewer && App.viewer.entities) {
            try { App.viewer.entities.remove(entity); } catch (e) {}
        }
    };

    /**
     * 计算当前渲染时刻的轨道参考帧。
     * 轨道环必须和卫星点使用同一时刻，否则点位正确但会落在旧历元轨道之外。
     */
    function getCurrentOrbitFrame() {
        var nowDate = (App.viewer && App.viewer.clock && window.Cesium)
            ? Cesium.JulianDate.toDate(App.viewer.clock.currentTime)
            : new Date();
        var jd = (nowDate.getTime() / 86400000) + 2440587.5;
        var epoch1950 = 2433281.5;
        var jd2000 = 2451545.0;
        return {
            jd: jd,
            unixSeconds: nowDate.getTime() / 1000,
            tsinceBase: (jd - epoch1950) * 1440,
            gmst: Cesium.Math.toRadians((280.4606 + 360.9856123 * (jd - jd2000)) % 360)
        };
    }

    function eciToFixedCartesian(eci, gmstRad) {
        var cg = Math.cos(gmstRad), sg = Math.sin(gmstRad);
        var x = eci.x * cg + eci.y * sg;
        var y = -eci.x * sg + eci.y * cg;
        return new Cesium.Cartesian3(x * 1000, y * 1000, eci.z * 1000);
    }

    function orbitalPeriodMinutes(td, sgp4rec) {
        var periodSec = parseFloat(td && td.period);
        if (isFinite(periodSec) && periodSec > 0) return periodSec / 60;
        var n = sgp4rec && (sgp4rec.n0dp || sgp4rec.no_kozai);
        if (isFinite(n) && n > 0) return (2 * Math.PI) / n;
        var meanMotion = parseFloat(td && td.meanMotion);
        if (isFinite(meanMotion) && meanMotion > 0) return 1440 / meanMotion;
        return 96;
    }

    function computeSgp4OrbitPositions(td, lowRes) {
        var rec = td && td._sgp4;
        if (!rec || rec.error || !App.SGP4 || typeof App.SGP4.propagate !== "function") return null;
        var frame = getCurrentOrbitFrame();
        var currentTsince = frame.tsinceBase - (rec.epoch || 0);
        var periodMin = orbitalPeriodMinutes(td, rec);
        var steps = lowRes ? 36 : 72;
        var positions = [];
        for (var i = 0; i <= steps; i++) {
            var tsince = currentTsince + periodMin * (i / steps);
            var eci = App.SGP4.propagate(rec, tsince);
            if (!eci) continue;
            positions.push(eciToFixedCartesian(eci, frame.gmst));
        }
        return positions.length >= 2 ? positions : null;
    }

    /**
     * 计算单颗卫星的 ECEF 位置（与轨道环 computeOrbitPositions 完全相同的算法）
     * @param {object} td — 目标数据（需包含 semiMajorAxis, eccentricity, inclination, raan, argPerigee, meanAnomaly, epochTime）
     * @returns {Cesium.Cartesian3} ECEF 坐标（米）
     */
    function computeSatEcef(td) {
        var a = td.semiMajorAxis, e = td.eccentricity;
        var inc = td.inclination, raan = td.raan || 0, argp = td.argPerigee || 0;
        var M_deg = td.meanAnomaly || 0;
        var epochTime = td.epochTime || (Date.now() / 1000);
        var frame = getCurrentOrbitFrame();
        var meanMotion = parseFloat(td.meanMotion);
        if (isFinite(meanMotion) && meanMotion > 0 && epochTime > 0) {
            M_deg += meanMotion * 360 * ((frame.unixSeconds - epochTime) / 86400);
        }
        var b = a * Math.sqrt(Math.max(1 - e * e, 0));
        var cos_g = Math.cos(frame.gmst), sin_g = Math.sin(frame.gmst);
        var incRad = Cesium.Math.toRadians(inc), raanRad = Cesium.Math.toRadians(raan);
        var argpRad = Cesium.Math.toRadians(argp), M_rad = Cesium.Math.toRadians(M_deg);
        var cos_i = Math.cos(incRad), sin_i = Math.sin(incRad);
        var cos_O = Math.cos(raanRad), sin_O = Math.sin(raanRad);
        var cos_w = Math.cos(argpRad), sin_w = Math.sin(argpRad);
        var E = M_rad;
        for (var jj = 0; jj < 8; jj++) E = M_rad + e * Math.sin(E);
        var cosE = Math.cos(E), sinE = Math.sin(E);
        var x_orb = a * (cosE - e), y_orb = b * sinE;
        var xp = x_orb * cos_w - y_orb * sin_w, yp = x_orb * sin_w + y_orb * cos_w;
        var xi = xp, yi = yp * cos_i, zi = yp * sin_i;
        var x_eci = xi * cos_O - yi * sin_O, y_eci = xi * sin_O + yi * cos_O;
        var x_ecef = x_eci * cos_g + y_eci * sin_g, y_ecef = -x_eci * sin_g + y_eci * cos_g;
        return new Cesium.Cartesian3(x_ecef * 1000, y_ecef * 1000, zi * 1000);
    }

    /**
     * 计算轨道环的 WGS84 位置数组（纯计算，无副作用）
     * @param {object} td     — 目标数据（轨道参数）
     * @param {boolean} lowRes — 低分辨率（36 步 vs 72 步）
     * @returns {Cesium.Cartesian3[]}
     */
    function computeOrbitPositions(td, lowRes) {
        var sgp4Positions = computeSgp4OrbitPositions(td, lowRes);
        if (sgp4Positions) return sgp4Positions;

        var a = td.semiMajorAxis, e = td.eccentricity;
        var inc = td.inclination, raan = td.raan || 0, argp = td.argPerigee || 0;
        var frame = getCurrentOrbitFrame();
        var b = a * Math.sqrt(Math.max(1 - e * e, 0));
        var cos_g = Math.cos(frame.gmst), sin_g = Math.sin(frame.gmst);
        var incRad = Cesium.Math.toRadians(inc), raanRad = Cesium.Math.toRadians(raan), argpRad = Cesium.Math.toRadians(argp);
        var cos_i = Math.cos(incRad), sin_i = Math.sin(incRad);
        var cos_O = Math.cos(raanRad), sin_O = Math.sin(raanRad);
        var cos_w = Math.cos(argpRad), sin_w = Math.sin(argpRad);
        var positions = [], steps = lowRes ? 36 : 72;
        for (var i = 0; i <= steps; i++) {
            var M = Cesium.Math.toRadians((i / steps) * 360), E = M;
            for (var j = 0; j < 8; j++) E = M + e * Math.sin(E);
            var cosE = Math.cos(E), sinE = Math.sin(E);
            var x_orb = a * (cosE - e), y_orb = b * sinE;
            var xp = x_orb * cos_w - y_orb * sin_w, yp = x_orb * sin_w + y_orb * cos_w;
            var xi = xp, yi = yp * cos_i, zi = yp * sin_i;
            var x_eci = xi * cos_O - yi * sin_O, y_eci = xi * sin_O + yi * cos_O, z_eci = zi;
            var x_ecef = x_eci * cos_g + y_eci * sin_g, y_ecef = -x_eci * sin_g + y_eci * cos_g;
            var cart = Cesium.Cartographic.fromCartesian(new Cesium.Cartesian3(x_ecef * 1000, y_ecef * 1000, z_eci * 1000));
            positions.push(Cesium.Cartesian3.fromDegrees(Cesium.Math.toDegrees(cart.longitude), Cesium.Math.toDegrees(cart.latitude), cart.height));
        }
        return positions;
    }

    /**
     * 创建卫星轨道环 Entity（仅用于第 2 层：选中卫星的高分辨率轨道）
     * @param {object} record — 卫星记录对象
     * @param {object} td     — 目标数据（轨道参数）
     * @param {Cesium.Color} color
     * @param {boolean} lowRes — 低分辨率模式（36 步 vs 72 步）
     */
    function addOrbitRing(record, td, color, lowRes) {
        var positions = computeOrbitPositions(td, lowRes);
        record._orbitLine = App.viewer.entities.add({
            polyline: { positions: positions, material: color.withAlpha(0.35), width: 1.5, clampToGround: false },
            show: (record.entity && record.entity.show !== false)
        });
    }

    /**
     * 为指定卫星类型构建合并轨道环 Primitive（异步 Worker 计算 + 合并顶点缓冲区）
     *
     *  流程：
     *   1. 收集该类型所有卫星的轨道参数
     *   2. 发送至 Worker 并行计算 ECEF 位置
     *   3. 回调中创建 GeometryInstances → Primitive
     *
     *  性能：
     *   - Worker 异步计算 → 主线程无阻塞
     *   - 所有轨道合并为 1 个 Primitive → 1 个 GPU draw call
     */
    function buildOrbitPrimitiveForType(satType) {
        // 清理旧 Primitive
        var oldPrim = App._orbitPrimitives[satType];
        if (oldPrim && oldPrim !== 'pending' && !oldPrim.isDestroyed()) {
            try { App.viewer.scene.primitives.remove(oldPrim); } catch (e) {}
        }
        // ★ 标记为 "pending"，防止 toggleBeamForType 误判
        App._orbitPrimitives[satType] = 'pending';

        var ids = Object.keys(App._satData || {});
        var orbitParams = [];
        var totalCandidates = 0;

        // 第一遍：统计数量
        for (var i = 0; i < ids.length; i++) {
            var sd = App._satData[ids[i]];
            if (sd && sd._satType === satType) {
                var td = sd._targetData;
                if (td && td.semiMajorAxis && td.eccentricity != null) totalCandidates++;
            }
        }

        // ★ 超大型星座：禁止构建合并轨道环
        if (totalCandidates > MAX_SATELLITES_FOR_ORBIT) {
            console.warn("[Orbit] 类型 '" + satType + "' 卫星数 " + totalCandidates
                + " 超过安全上限 " + MAX_SATELLITES_FOR_ORBIT + "，仅支持单颗卫星轨道。"
                + " 批量轨道环已禁用以防止崩溃。");
            App._orbitPrimitives[satType] = null;
            return;
        }

        // ★ 超过单 Primitive 上限时随机采样
        var sampleRatio = 1.0;
        if (totalCandidates > MAX_ORBITS_PER_PRIMITIVE) {
            sampleRatio = MAX_ORBITS_PER_PRIMITIVE / totalCandidates;
        }

        // 第二遍：收集轨道参数
        for (var i = 0; i < ids.length; i++) {
            var sd = App._satData[ids[i]];
            if (!sd || sd._satType !== satType) continue;
            var td = sd._targetData;
            if (!td || !td.semiMajorAxis || td.eccentricity == null) continue;

            if (totalCandidates > MAX_ORBITS_PER_PRIMITIVE && Math.random() > sampleRatio) continue;

            orbitParams.push({
                id: parseInt(ids[i], 10),
                a: parseFloat(td.semiMajorAxis) || 7000,
                e: parseFloat(td.eccentricity) || 0,
                inc: parseFloat(td.inclination) || 0,
                raan: parseFloat(td.raan) || 0,
                argp: parseFloat(td.argPerigee) || 0,
                meanAnomaly: parseFloat(td.meanAnomaly) || 0,
                meanMotion: parseFloat(td.meanMotion) || 0,
                epochTime: parseFloat(td.epochTime) || (Date.now() / 1000),
                periodMinutes: orbitalPeriodMinutes(td, sd._sgp4 || td._sgp4),
                sgp4rec: sd._sgp4 || td._sgp4 || null,
                lowRes: true
            });
        }

        if (orbitParams.length === 0) {
            console.log("[Orbit] buildPrimitive: 类型 '" + satType + "' 无可用轨道数据");
            App._orbitPrimitives[satType] = null;
            return;
        }

        var color = App.SAT_TYPE_COLORS[satType] ||
            App.SAT_TYPE_PALETTE[Object.keys(App._orbitPrimitives).length % App.SAT_TYPE_PALETTE.length];

        console.log("[Orbit] buildPrimitive: 类型 '" + satType + "' 收集 " + orbitParams.length
            + " 条轨道参数 (候选 " + totalCandidates + "), 发送至 Worker 计算...");

        // ★ 异步：Worker 计算轨道位置 → 回调中创建 Primitive
        var worker = getSgp4Worker();
        if (worker && _workerReady) {
            var requestId = 'orbit_' + satType.replace(/[^a-zA-Z0-9]/g, '_') + '_' + Date.now();
            var orbitFrame = getCurrentOrbitFrame();
            _workerOrbitCallbacks[requestId] = function (data) {
                createOrbitPrimitiveFromData(satType, data, color, orbitParams.length);
            };
            worker.postMessage({
                type: 'buildOrbits',
                requestId: requestId,
                orbits: orbitParams,
                tsinceBase: orbitFrame.tsinceBase,
                gmst: orbitFrame.gmst
            });
        } else {
            // ★ 降级：同步主线程计算（直接创建 GeometryInstance，兼容旧路径）
            console.log("[Orbit] Worker 不可用，使用主线程同步计算");
            var syncInstances = [];
            for (var j = 0; j < orbitParams.length; j++) {
                var op = orbitParams[j];
                try {
                    var syncPositions = computeOrbitPositions({
                        semiMajorAxis: op.a, eccentricity: op.e,
                        inclination: op.inc, raan: op.raan, argPerigee: op.argp,
                        meanAnomaly: op.meanAnomaly, meanMotion: op.meanMotion,
                        epochTime: op.epochTime, period: op.periodMinutes * 60,
                        _sgp4: op.sgp4rec
                    }, true);
                    if (syncPositions.length >= 2) {
                        syncInstances.push(new Cesium.GeometryInstance({
                            geometry: new Cesium.PolylineGeometry({
                                positions: syncPositions,
                                width: 1.5,
                                vertexFormat: Cesium.PolylineMaterialAppearance.VERTEX_FORMAT
                            })
                        }));
                    }
                } catch (e) { /* skip */ }
            }
            if (syncInstances.length > 0) {
                var syncPrimitive = App.viewer.scene.primitives.add(new Cesium.Primitive({
                    geometryInstances: syncInstances,
                    appearance: new Cesium.PolylineMaterialAppearance({
                        material: Cesium.Material.fromType('Color', { color: color.withAlpha(0.35) }),
                        translucent: true
                    }),
                    show: false,
                    asynchronous: true
                }));
                syncPrimitive._orbitCount = syncInstances.length;
                App._orbitPrimitives[satType] = syncPrimitive;
                console.log("[Orbit] createPrimitive (sync): 类型 '" + satType + "' Primitive 就绪 ("
                    + syncInstances.length + " 条轨道)");
                // ★ 自动显示（用户之前请求过）
                if (App._beamPendingShow && App._beamPendingShow[satType]) {
                    delete App._beamPendingShow[satType];
                    syncPrimitive.show = true;
                    if (App.viewer && App.viewer.scene) App.viewer.scene.requestRender();
                    console.log("[Orbit] 类型 '" + satType + "' 自动显示（sync, 用户先前请求）");
                    if (typeof App.updateSatTypeList === "function") App.updateSatTypeList();
                }
            } else {
                App._orbitPrimitives[satType] = null;
            }
        }
    }

    /**
     * 从 Worker 返回的位置数据创建合并 Primitive
     * @param {string} satType
     * @param {Array} data        — [{id, positions: Float32Array}, ...]
     * @param {Cesium.Color} color
     * @param {number} totalCount — 原始轨道数（用于日志）
     */
    function createOrbitPrimitiveFromData(satType, data, color, totalCount) {
        var instances = [];
        var vertexCount = 0;

        for (var i = 0; i < data.length; i++) {
            var item = data[i];
            var positions = item.positions;
            if (!positions || positions.length < 6) continue;

            var numVerts = positions.length / 3;
            var cartPositions = new Array(numVerts);
            for (var v = 0; v < numVerts; v++) {
                cartPositions[v] = new Cesium.Cartesian3(
                    positions[v * 3] * 1000,
                    positions[v * 3 + 1] * 1000,
                    positions[v * 3 + 2] * 1000
                );
            }

            try {
                instances.push(new Cesium.GeometryInstance({
                    geometry: new Cesium.PolylineGeometry({
                        positions: cartPositions,
                        width: 1.5,
                        vertexFormat: Cesium.PolylineMaterialAppearance.VERTEX_FORMAT
                    })
                }));
                vertexCount += numVerts;
            } catch (e) {
                // skip malformed
            }

            // ★ 立即释放中间数组，PolylineGeometry 内部已拷贝数据
            item.positions = null;
            cartPositions = null;
        }
        data = null;  // ★ 释放整个 data 数组引用

        if (instances.length === 0) {
            console.warn("[Orbit] createPrimitive: 类型 '" + satType + "' 无有效几何实例");
            App._orbitPrimitives[satType] = null;
            return;
        }

        var primitive = App.viewer.scene.primitives.add(new Cesium.Primitive({
            geometryInstances: instances,
            appearance: new Cesium.PolylineMaterialAppearance({
                material: Cesium.Material.fromType('Color', { color: color.withAlpha(0.35) }),
                translucent: true
            }),
            show: false,
            asynchronous: true
        }));

        primitive._orbitCount = instances.length;
        App._orbitPrimitives[satType] = primitive;
        console.log("[Orbit] createPrimitive: 类型 '" + satType + "' Primitive 就绪 ("
            + instances.length + " 条轨道, " + vertexCount + " 顶点, 1 draw call)");

        // ★ 用户之前请求过显示 → 自动显示
        if (App._beamPendingShow && App._beamPendingShow[satType]) {
            delete App._beamPendingShow[satType];
            primitive.show = true;
            if (App.viewer && App.viewer.scene) App.viewer.scene.requestRender();
            console.log("[Orbit] 类型 '" + satType + "' 自动显示（用户先前请求）");
            if (typeof App.updateSatTypeList === "function") App.updateSatTypeList();
        }
    }

    function removeOrbitRing(record) {
        if (record._orbitLine) { App.viewer.entities.remove(record._orbitLine); record._orbitLine = null; }
    }

    // ---- 波束 ----
    // 安全上限：防止 ArrayBuffer 溢出（浏览器单次分配限制 ~1GB，此处保守限制几何尺寸）
    var BEAM_MAX_RANGE  = 5000000;   // 最大波束范围 5000 km
    var BEAM_MAX_RADIUS = 2000000;   // 最大波束半径 2000 km
    var BEAM_MAX_LENGTH = 5000000;   // 最大波束长度 5000 km
    var _beamStartTimes = {};

    function removeBeamPrimitive(record) {
        record._beamRemoved = true;
        if (record._beamPrim) {
            try {
                if (!record._beamPrim.isDestroyed()) {
                    App.viewer.scene.primitives.remove(record._beamPrim);
                }
            } catch (e) { /* 静默清理 */ }
            record._beamPrim = null;
        }
        if (record._beamListener) {
            App.viewer.scene.preRender.removeEventListener(record._beamListener);
            record._beamListener = null;
        }
        if (record._beamTid) delete _beamStartTimes[record._beamTid];
    }

    function buildConeMatrix(rec, time) {
        if (!rec || !rec.positionProperty) return null;
        var satPos = rec.positionProperty.getValue(time);
        if (!Cesium.defined(satPos)) return null;
        var carto = Cesium.Cartographic.fromCartesian(satPos);
        var lng = Cesium.Math.toDegrees(carto.longitude), lat = Cesium.Math.toDegrees(carto.latitude), altM = carto.height;
        // 扫描动画：根据时间计算当前方位角
        var az = rec._beamAz || 0;
        if (rec._beamScan) {
            var elapsed = (time.dayNumber - rec._beamScanStartDay) * 86400;
            if (elapsed > 0) {
                var sweep = rec._beamSe - rec._beamSs;
                var period = (sweep !== 0) ? Math.abs(sweep) / (rec._beamSp || 10) * 2 : 10;
                var phase = (elapsed % period) / period;
                az = rec._beamSs + sweep * (phase < 0.5 ? phase * 2 : 2 - phase * 2);
            }
        }
        var el = rec._beamEl || 0, maxR = rec._beamRange || 100000, nearR = rec._beamNear || 0;
        var len = maxR - Math.max(nearR, 0);
        var azRad = Cesium.Math.toRadians(az), elRad = Cesium.Math.toRadians(el);
        var enuDir = new Cesium.Cartesian3(Math.cos(elRad) * Math.sin(azRad), Math.cos(elRad) * Math.cos(azRad), Math.sin(elRad));
        var enuToEcef = Cesium.Transforms.eastNorthUpToFixedFrame(Cesium.Cartesian3.fromDegrees(lng, lat, altM));
        var ecefDir = Cesium.Matrix4.multiplyByPointAsVector(enuToEcef, enuDir, new Cesium.Cartesian3());
        var cross = Cesium.Cartesian3.cross(Cesium.Cartesian3.UNIT_Z, ecefDir, new Cesium.Cartesian3());
        var dot = Cesium.Cartesian3.dot(Cesium.Cartesian3.UNIT_Z, ecefDir);
        var rotQuat = new Cesium.Quaternion(cross.x, cross.y, cross.z, dot + 1);
        Cesium.Quaternion.normalize(rotQuat, rotQuat);
        var offset = Math.max(nearR, 0) + len / 2;
        var center = Cesium.Cartesian3.add(satPos, Cesium.Cartesian3.multiplyByScalar(ecefDir, offset, new Cesium.Cartesian3()), new Cesium.Cartesian3());
        return Cesium.Matrix4.fromTranslationQuaternionRotationScale(center, rotQuat, new Cesium.Cartesian3(1, 1, 1));
    }

    /** 创建波束 CylinderGeometry（带安全裁剪） */
    function createBeamGeometry(rec) {
        var range  = Math.min(rec._beamRange || 100000, BEAM_MAX_RANGE);
        var nearR  = Math.min(rec._beamNear || 0, range * 0.9);
        var hbwDeg = Math.min(rec._beamHbw || 10, 90);
        var len    = Math.max(range - nearR, 1000);
        var hbwRad = Cesium.Math.toRadians(hbwDeg / 2);
        var topR   = Math.max(Math.tan(hbwRad) * range, 100);

        // 裁剪到绝对安全上限
        len  = Math.min(len, BEAM_MAX_LENGTH);
        topR = Math.min(topR, BEAM_MAX_RADIUS);

        return { geometry: new Cesium.CylinderGeometry({ length: len, topRadius: topR, bottomRadius: 0 }),
                 length: len, topRadius: topR };
    }

    function updateBeamForSatellite(target, record) {
        if (!record._isModelMode) return;
        var dtype = (target.deviceType != null) ? target.deviceType : target.typeIdx;
        if (dtype !== 2) return;
        if (!target.BeamFlag) { removeBeamPrimitive(record); return; }

        record._beamRemoved = false;
        record._beamAz    = parseFloat(target.azimuth) || 0;
        record._beamEl    = parseFloat(target.elevation) || 0;
        record._beamHbw   = Math.min(parseFloat(target.horizontalBeamWidth) || 10, 90);
        record._beamVbw   = Math.min(parseFloat(target.verticalBeamWidth) || 10, 90);
        record._beamRange = Math.min(parseFloat(target.range) || 100000, BEAM_MAX_RANGE);
        record._beamNear  = Math.min(parseFloat(target.nearRange) || 0, record._beamRange * 0.9);
        record._beamScan  = target.enableScan === 1;
        record._beamSs    = parseFloat(target.scanStart) || -30;
        record._beamSe    = parseFloat(target.scanEnd) || 30;
        record._beamSp    = parseFloat(target.scanSpeed) || 10;
        record._beamTid   = target.id;
        record._beamScanStartDay = Cesium.JulianDate.now().dayNumber;

        var color = App.TARGET_COLORS[(target.id - 1) % App.TARGET_COLORS.length];
        var appearance = new Cesium.MaterialAppearance({
            material: Cesium.Material.fromType('Color', { color: color.withAlpha(0.4) }),
            translucent: true, closed: false, flat: true
        });

        // 如果 primitive 不存在，创建；如果存在但几何尺寸变了，重建
        var needCreate = !record._beamPrim;
        if (!needCreate && record._beamPrim) {
            try {
                if (record._beamPrim.isDestroyed()) {
                    needCreate = true;
                }
            } catch (e) { needCreate = true; }
        }

        if (needCreate) {
            // 首次创建：使用 Primitive.modelMatrix 承载变换，GeometryInstance 用单位矩阵
            try {
                var bm = createBeamGeometry(record);
                record._beamLen    = bm.length;
                record._beamRadius = bm.topRadius;

                record._beamPrim = App.viewer.scene.primitives.add(new Cesium.Primitive({
                    geometryInstances: new Cesium.GeometryInstance({ geometry: bm.geometry }),
                    modelMatrix: buildConeMatrix(record, Cesium.JulianDate.now()) || Cesium.Matrix4.IDENTITY,
                    appearance: appearance,
                    asynchronous: true,  // 异步处理，不阻塞主线程
                    show: (record.entity && record.entity.show !== false)
                }));
            } catch (e) {
                console.error("[Beam] 创建波束几何失败:", e.message);
                return;
            }
        }

        // preRender：仅更新 modelMatrix，不重建几何（除非尺寸变化）
        var self = record;
        if (!record._beamListener) {
            record._beamListener = App.viewer.scene.preRender.addEventListener(function (scene, time) {
                if (self._beamRemoved) return;
                if (!self._beamPrim) return;
                try {
                    if (self._beamPrim.isDestroyed()) return;
                } catch (e) { return; }

                // 检查束宽是否变化 → 需要重建几何
                var curHbw = self._beamHbw || 10;
                var curRange = self._beamRange || 100000;
                var curNear = self._beamNear || 0;
                var newLen = Math.max(curRange - Math.max(curNear, 0), 1000);
                var newR = Math.max(Math.tan(Cesium.Math.toRadians(curHbw / 2)) * curRange, 100);
                newLen = Math.min(newLen, BEAM_MAX_LENGTH);
                newR   = Math.min(newR, BEAM_MAX_RADIUS);

                if (self._beamLen !== newLen || self._beamRadius !== newR) {
                    // 尺寸变化 → 重建几何
                    try {
                        App.viewer.scene.primitives.remove(self._beamPrim);
                    } catch (e) {}
                    try {
                        var bm2 = createBeamGeometry(self);
                        self._beamLen    = bm2.length;
                        self._beamRadius = bm2.topRadius;
                        self._beamPrim = App.viewer.scene.primitives.add(new Cesium.Primitive({
                            geometryInstances: new Cesium.GeometryInstance({ geometry: bm2.geometry }),
                            modelMatrix: buildConeMatrix(self, time) || Cesium.Matrix4.IDENTITY,
                            appearance: appearance,
                            asynchronous: true,
                            show: (self.entity && self.entity.show !== false)
                        }));
                    } catch (e) {
                        console.error("[Beam] 重建波束几何失败:", e.message);
                    }
                    return;
                }

                // 仅更新变换矩阵（最常见路径 — 零几何开销）
                var mat = buildConeMatrix(self, time);
                if (mat && self._beamPrim && !self._beamPrim.isDestroyed()) {
                    self._beamPrim.modelMatrix = mat;
                }
            });
        }
    }

    function tdToString(td) {
        if (!td) return "";
        return (td.alias || td.name || ("NORAD-" + (td.noradId || td.id))) + " — " + (td.type || td.missionPurpose || "");
    }

    function installCameraAltitudeListener() {
        if (_cameraListenerInstalled) return;
        _cameraListenerInstalled = true;
        App.viewer.camera.moveEnd.addEventListener(function () {
            if (App._upgradedSatelliteId === null) return;
            if (App.selectedTargetId !== null) return;
            if (App._upgradeCooldown && Date.now() - App._upgradeCooldown < 500) return;
            var height = App.viewer.camera.positionCartographic.height;
            if (height > SATELLITE_MODEL_ALTITUDE_THRESHOLD) {
                App.downgradeSatelliteToPoint(App._upgradedSatelliteId);
            }
        });
    }

    // ============================================================
    //  显隐 / 移除
    // ============================================================
    App.handleSetVisible = function (id, visible) {
        var data = App.targetEntities[id];
        if (data && data.entity) data.entity.show = visible;
        if (data && data._orbitLine) data._orbitLine.show = visible;
        if (data && data._beamPrim && !data._beamPrim.isDestroyed()) data._beamPrim.show = visible;
        var sd = App._satData[id];
        if (sd && sd.point) sd.point.show = visible;
    };

    App.handleRemoveEntity = function (id) {
        var data = App.targetEntities[id];
        if (data) {
            var wasSelected = App.selectedTargetId === id;
            if (App._upgradedSatelliteId === id) App._upgradedSatelliteId = null;
            if (wasSelected) App.selectedTargetId = null;
            if (wasSelected) {
                App._stableFollowEnabled = false;
                App._followCameraOffset = null;
                App._followLastSatPos = null;
            }
            removeBeamPrimitive(data);
            removeOrbitRing(data);
            App.viewer.entities.remove(data.entity);
            delete App.targetEntities[id];
        }
        var sd = App._satData[id];
        if (sd) {
            // 清理预创建的轨道环
            if (sd._orbitLine) {
                try { App.viewer.entities.remove(sd._orbitLine); } catch (e) {}
                sd._orbitLine = null;
            }
            if (sd.point) { App._satPoints.remove(sd.point); delete App._satData[id]; }
        }
    };

    // ============================================================
    //  SGP4 传播：基于 Web Worker，500ms 间隔，主线程零阻塞
    //  降级方案：Worker 不可用时回退到主线程计算
    // ============================================================
    var _sgp4Timer = null;
    var _sgp4Running = false;
    var SGP4_INTERVAL = 500;

    function startSgp4UpdateLoop() {
        if (_sgp4Timer) return;

        _sgp4Timer = setInterval(function () {
            if (!App.viewer || !App._satPoints) return;
            if (_sgp4Running) return;
            _sgp4Running = true;

            try {
                var worker = getSgp4Worker();
                if (worker && _workerReady) {
                    // ★ Worker 模式：仅发送时间参数，Worker 异步计算后回调 applyWorkerPositions
                    var nowDate = Cesium.JulianDate.toDate(App.viewer.clock.currentTime);
                    var jd = (nowDate.getTime() / 86400000) + 2440587.5;
                    var epoch1950 = 2433281.5;
                    var tsinceBase = (jd - epoch1950) * 1440;
                    var jd2000 = 2451545.0;
                    var gmstRad = Cesium.Math.toRadians((280.4606 + 360.9856123 * (jd - jd2000)) % 360);

                    worker.postMessage({
                        type: 'update',
                        tsinceBase: tsinceBase,
                        gmst: gmstRad
                    });
                    // applyWorkerPositions 会在 worker.onmessage 中被调用
                } else {
                    // ★ 降级：主线程模式（Worker 不可用时）
                    fallbackMainThreadUpdate();
                }
            } finally {
                _sgp4Running = false;
            }
        }, SGP4_INTERVAL);
    }

    /** 降级方案：主线程 SGP4 更新（当 Worker 不可用时） */
    function fallbackMainThreadUpdate() {
        var now = Cesium.JulianDate.toDate(App.viewer.clock.currentTime);
        var jd = (now.getTime() / 86400000) + 2440587.5;
        var epoch1950 = 2433281.5;
        var tsinceBase = (jd - epoch1950) * 1440;
        var jd2000 = 2451545.0;
        var daysJ2000 = jd - jd2000;
        var gmst = Cesium.Math.toRadians((280.4606 + 360.9856123 * daysJ2000) % 360);
        var cg = Math.cos(gmst), sg = Math.sin(gmst);

        var ids = Object.keys(App._satData);
        var totalSats = ids.length;
        var count = 0;

        for (var i = 0; i < totalSats; i++) {
            if (totalSats > MAX_SGP4_UPDATES && count >= MAX_SGP4_UPDATES) {
                if (ids[i] != App.selectedTargetId) continue;
            }
            var sd = App._satData[ids[i]];
            if (!sd || !sd._sgp4) continue;

            var tsince = tsinceBase - (sd._sgp4.epoch || 0);
            var eci = App.SGP4.propagate(sd._sgp4, tsince);
            if (!eci) continue;

            var ex = eci.x * cg + eci.y * sg;
            var ey = -eci.x * sg + eci.y * cg;
            var cart = Cesium.Cartographic.fromCartesian(
                new Cesium.Cartesian3(ex * 1000, ey * 1000, eci.z * 1000));
            var lng = Cesium.Math.toDegrees(cart.longitude);
            var lat = Cesium.Math.toDegrees(cart.latitude);
            var alt = cart.height;

            sd.point.position = Cesium.Cartesian3.fromDegrees(lng, lat, alt);
            sd.pos = Cesium.Cartesian3.fromDegrees(lng, lat, alt);
            sd.lastSeen = Date.now();
            syncSatelliteEntityPosition(ids[i], sd.pos, App.viewer.clock.currentTime);
            count++;
        }
    }

    var _sgp4InitCheck = setInterval(function () {
        if (App.viewer) { clearInterval(_sgp4InitCheck); initSatPoints(); /* SGP4 默认关闭，由按钮控制 */ }
    }, 1000);

    // 卫星运动开关（右上角按钮调用）
    var _sgp4MotionOn = false;
    function syncSatMotionButton(on) {
        var btn = document.getElementById("btnToggleMotion");
        if (!btn) return;
        if (on) {
            btn.style.background = "#1a3a1a";
            btn.style.color = "#4caf50";
            btn.title = "SGP4 motion on";
            btn.innerHTML = "&#128752; &#36816;&#21160;&#20013;";
        } else {
            btn.style.background = "#303036";
            btn.style.color = "#888";
            btn.title = "SGP4 motion off";
            btn.innerHTML = "&#128752; &#36816;&#21160;";
        }
    }

    App.setSatMotionEnabled = function (enabled) {
        enabled = !!enabled;
        if (_sgp4MotionOn === enabled) {
            syncSatMotionButton(_sgp4MotionOn);
            return _sgp4MotionOn;
        }
        _sgp4MotionOn = enabled;
        if (_sgp4MotionOn) {
            startSgp4UpdateLoop();
        } else {
            stopSgp4UpdateLoop();
        }
        syncSatMotionButton(_sgp4MotionOn);
        return _sgp4MotionOn;
    };
    App.toggleSatMotion = function () {
        return App.setSatMotionEnabled(!_sgp4MotionOn);
    };
    App._isSatMotionOn = function () { return _sgp4MotionOn; };

    function stopSgp4UpdateLoop() {
        if (_sgp4Timer) { clearInterval(_sgp4Timer); _sgp4Timer = null; }
        _sgp4Running = false;
    }

})();
