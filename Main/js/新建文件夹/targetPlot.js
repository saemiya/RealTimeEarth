/* ========================================
   targetPlot.js — 目标实体创建、更新与超时销毁（标绘）

   职责：
     1. 根据 WebSocket 数据创建/更新 Cesium Entity（标绘）
     2. 卫星使用 SampledPositionProperty + 速度朝向 + 光尾迹
     3. 地面目标使用椭圆标记 + 标签
     4. 按目标类型设置不同的超时销毁规则

   依赖：mapConfig.js（App.viewer）
   产出：App.handleTargetData()  由 websocket.js 调用的主入口
   ======================================== */

var App = window.App || {};

(function () {

    // ============================================================
    // 卫星 SVG 图标（base64 内联）
    //   太阳能板 + 天线 + 中心光点
    // ============================================================
    App.SATELLITE_ICON = "data:image/svg+xml;base64," + btoa(
        '<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48" viewBox="0 0 48 48">' +
        '<rect x="4" y="20" width="14" height="4" rx="1" fill="#4488ff"/>' +    // 左太阳能板
        '<rect x="30" y="20" width="14" height="4" rx="1" fill="#4488ff"/>' +    // 右太阳能板
        '<rect x="20" y="8" width="8" height="32" rx="2" fill="#ccc"/>' +        // 主体
        '<circle cx="24" cy="24" r="6" fill="#ffcc00" stroke="#ff8800" stroke-width="2"/>' +  // 核心
        '<circle cx="24" cy="24" r="2" fill="#fff"/>' +                          // 中心亮点
        '<line x1="6" y1="22" x2="18" y2="22" stroke="#fff" stroke-width="0.5" opacity="0.8"/>' +
        '<line x1="30" y1="22" x2="42" y2="22" stroke="#fff" stroke-width="0.5" opacity="0.8"/>' +
        '</svg>'
    );

    // ============================================================
    // 目标颜色表（按 id 轮换）
    //   红 → 蓝 → 绿 → 橙
    // ============================================================
    App.TARGET_COLORS = [
        Cesium.Color.fromCssColorString("#FF4444"),    // 目标1 红
        Cesium.Color.fromCssColorString("#4488FF"),    // 目标2 蓝
        Cesium.Color.fromCssColorString("#44FF44"),    // 目标3 绿
        Cesium.Color.fromCssColorString("#FFAA00"),    // 目标4 橙
    ];

    // ============================================================
    // 已标绘实体注册表
    //   key: 目标 id
    //   value: { entity, positionProperty, typeIdx, lastSeen }
    // ============================================================
    App.targetEntities = {};

    // ============================================================
    // 目标超时销毁配置（秒），按 typeIdx 索引
    //   服务端不再推送某目标后，前端延迟此时间再撤销标绘
    // ============================================================
    var TIMEOUT_SEC = [];
    TIMEOUT_SEC[0] = 999999;  // TARGET_PLANE      飞机   不销毁
    TIMEOUT_SEC[1] = 999999;  // TARGET_SHIP       船     不销毁
    TIMEOUT_SEC[2] = 999999;  // TARGET_CAR        车     不销毁
    TIMEOUT_SEC[3] = 999999;  // TARGET_PERSON     人员   不销毁
    TIMEOUT_SEC[4] = 999999;  // TARGET_STATIC     静目标 不销毁
    TIMEOUT_SEC[5] = 999999;  // TARGET_SATELLITE  卫星   不销毁
    TIMEOUT_SEC[6] = 999999;  // TARGET_OTHER      其他   不销毁

    /**
     * N 秒内无新数据到达 → 自动冻结实体位置（停止外推漂移）
     * 新数据到达后立即恢复外推，保证移动平滑
     */
    var FREEZE_DELAY_MS = 5000;  // 5 秒无数据则冻结

    /**
     * 查询某类型目标的超时时间
     * @param {number} typeIdx — 对应服务端 TargetType 枚举
     * @returns {number} 超时秒数
     */
    function getTimeout(typeIdx) {
        return (typeof TIMEOUT_SEC[typeIdx] === "number") ? TIMEOUT_SEC[typeIdx] : 1800;
    }

    /**
     * 生成 Cesium Entity 点击时弹出的 HTML 描述
     * @param {Object} target — WebSocket 传来的目标数据
     * @returns {string} HTML 表格字符串
     */
    function createDescription(target) {
        var altKm = target.alt ? parseFloat(target.alt).toFixed(1) : "--";
        var radInfo = "";
        if (target.radiations && target.radiations.length > 0) {
            radInfo = "<tr><td>辐射源:</td><td>" + target.radiations.length + " 个</td></tr>";
        }
        var beamInfo = "";
        if (target.BeamFlag === 1) {
            beamInfo = "<tr><td>波束方位:</td><td>" + (parseFloat(target.azimuth)||0).toFixed(1) + "°</td></tr>" +
                       "<tr><td>波束俯仰:</td><td>" + (parseFloat(target.elevation)||0).toFixed(1) + "°</td></tr>" +
                       "<tr><td>作用距离:</td><td>" + ((parseFloat(target.range)||0)/1000).toFixed(1) + " km</td></tr>" +
                       (target.enableScan === 1 ? "<tr><td>扫描:</td><td>" + (parseFloat(target.scanStart)||0).toFixed(0) + "°~" + (parseFloat(target.scanEnd)||0).toFixed(0) + "°</td></tr>" : "");
        }
        var html = '<table style="font-size:13px">' +
            "<tr><td>ID:</td><td><b>" + target.id + "</b></td></tr>" +
            "<tr><td>名称:</td><td><b>" + target.name + "</b></td></tr>" +
            "<tr><td>纬度:</td><td>" + parseFloat(target.lat).toFixed(4) + "°</td></tr>" +
            "<tr><td>经度:</td><td>" + parseFloat(target.lng).toFixed(4) + "°</td></tr>" +
            "<tr><td>高度:</td><td>" + altKm + " km</td></tr>" +
            beamInfo +
            radInfo +
            "</table>";
        return html;
    }

    /**
     * 获取或创建目标的 Cesium Entity
     *   首次出现 → 创建 entity + positionProperty 并注册到 App.targetEntities
     *   已存在   → 直接返回已有记录
     *
     * 卫星（typeIdx === 5）：
     *   - SampledPositionProperty 平滑插值
     *   - VelocityOrientationProperty 自动朝向
     *   - 太阳能板 SVG 图标
     *   - PolylineGlowMaterialProperty 光尾迹
     *
     * 地面目标：
     *   - 半透明椭圆标记（半径 20km）
     *   - 文字标签
     *
     * @param {Object} target — WebSocket 目标数据
     * @returns {Object} { entity, positionProperty, typeIdx, lastSeen }
     */
    function getOrCreateEntity(target) {
        // 已存在 → 直接返回
        if (App.targetEntities[target.id]) return App.targetEntities[target.id];

        var color   = App.TARGET_COLORS[(target.id - 1) % App.TARGET_COLORS.length];
        var lng     = parseFloat(target.lng);
        var lat     = parseFloat(target.lat);
        var altKm   = target.alt ? parseFloat(target.alt) : 0;
        var altM    = altKm * 1000;                     // km → m
        var dtype  = (target.deviceType != null) ? target.deviceType : target.typeIdx;
        var isPlane = (dtype === 0);                     // 飞机
        var isShip  = (dtype === 1);                     // 舰船
        var isSat   = (dtype === 2);                     // 卫星
        var entityOpts, positionProperty = null;

        // ---- 飞机实体（3D glTF 模型）----
        if (isPlane) {
            console.log("[标绘] 创建飞机 entity, id=" + target.id + " name=" + target.name);

            positionProperty = new Cesium.SampledPositionProperty();
            positionProperty.forwardExtrapolationType = Cesium.ExtrapolationType.EXTRAPOLATE;
            positionProperty.addSample(Cesium.JulianDate.now(),
                Cesium.Cartesian3.fromDegrees(lng, lat, altM));

            // 速度方向 + 模型自身旋转偏移（90° CCW）
            var velOrient = new Cesium.VelocityOrientationProperty(positionProperty);
            var modelOffset = Cesium.Quaternion.fromAxisAngle(Cesium.Cartesian3.UNIT_Z, Cesium.Math.toRadians(90));

            try {
                entityOpts = {
                    id: "plane-" + target.id,
                    name: target.name,
                    position: positionProperty,
                    // 自定义朝向：heading - 90°（模型正向旋转修正）
                    orientation: new Cesium.CallbackProperty(function(time, result) {
                        var base = velOrient.getValue(time, result);
                        if (!Cesium.defined(base)) return base;
                        return Cesium.Quaternion.multiply(base, modelOffset, result);
                    }, false),
                    model: {
                        uri: "/models/plane/scene.gltf",
                        scale: 15.0,
                        minimumPixelSize: 32,
                    },
                    path: {
                        leadTime: 0,
                        trailTime: 86400,       // 24 小时航迹
                        resolution: 2,
                        material: color,
                        width: 2,
                    },
                    label: {
                        text: target.name,
                        font: "12px sans-serif",
                        fillColor: color,
                        outlineColor: Cesium.Color.BLACK,
                        outlineWidth: 2,
                        style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                        verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                        pixelOffset: new Cesium.Cartesian2(0, -40),
                        showBackground: true,
                        backgroundColor: Cesium.Color.BLACK.withAlpha(0.6),
                    },
                    description: createDescription(target),
                };
            } catch (e) {
                console.error("[标绘] 飞机 model 创建失败:", e);
                entityOpts = {
                    id: "plane-" + target.id,
                    name: target.name,
                    position: Cesium.Cartesian3.fromDegrees(lng, lat, altM),
                    point: { pixelSize: 8, color: color },
                    label: { text: target.name, font: "12px sans-serif", fillColor: color },
                    description: createDescription(target),
                };
            }

        // ---- 舰船实体（3D glTF 模型）----
        } else if (isShip) {
            console.log("[标绘] 创建舰船 entity, id=" + target.id + " name=" + target.name);

            positionProperty = new Cesium.SampledPositionProperty();
            positionProperty.forwardExtrapolationType = Cesium.ExtrapolationType.EXTRAPOLATE;
            positionProperty.addSample(Cesium.JulianDate.now(),
                Cesium.Cartesian3.fromDegrees(lng, lat, 0));  // 海平面

            var shipVelOrient = new Cesium.VelocityOrientationProperty(positionProperty);
            var shipOffset = Cesium.Quaternion.fromAxisAngle(Cesium.Cartesian3.UNIT_Z, Cesium.Math.toRadians(90));

            try {
                entityOpts = {
                    id: "ship-" + target.id,
                    name: target.name,
                    position: positionProperty,
                    orientation: new Cesium.CallbackProperty(function(time, result) {
                        var base = shipVelOrient.getValue(time, result);
                        if (!Cesium.defined(base)) return base;
                        return Cesium.Quaternion.multiply(base, shipOffset, result);
                    }, false),
                    model: {
                        uri: "/models/warShip/scene.gltf",
                        scale: 2.7,
                        minimumPixelSize: 28,
                    },
                    path: {
                        leadTime: 0,
                        trailTime: 86400,
                        resolution: 5,
                        material: color,
                        width: 2,
                    },
                    label: {
                        text: target.name,
                        font: "12px sans-serif",
                        fillColor: color,
                        outlineColor: Cesium.Color.BLACK,
                        outlineWidth: 2,
                        style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                        verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                        pixelOffset: new Cesium.Cartesian2(0, -36),
                        showBackground: true,
                        backgroundColor: Cesium.Color.BLACK.withAlpha(0.6),
                    },
                    description: createDescription(target),
                };
            } catch (e) {
                console.error("[标绘] 舰船 model 创建失败:", e);
                entityOpts = {
                    id: "ship-" + target.id,
                    name: target.name,
                    position: Cesium.Cartesian3.fromDegrees(lng, lat, 0),
                    point: { pixelSize: 8, color: color },
                    label: { text: target.name, font: "12px sans-serif", fillColor: color },
                    description: createDescription(target),
                };
            }

        } else if (isSat) {
            // ---- 卫星实体 ----
            console.log("[标绘] 创建卫星 entity, alt=" + altKm + "km, pos=(" + lng + "," + lat + ")");

            // SampledPositionProperty：按时间采样，Cesium 自动插值
            positionProperty = new Cesium.SampledPositionProperty();
            positionProperty.forwardExtrapolationType = Cesium.ExtrapolationType.EXTRAPOLATE;
            positionProperty.addSample(Cesium.JulianDate.now(),
                Cesium.Cartesian3.fromDegrees(lng, lat, altM));

            try {
                entityOpts = {
                    id: "sat-" + target.id,
                    name: target.name,
                    position: positionProperty,
                    // 由速度自动计算朝向（卫星头部始终朝飞行方向）
                    orientation: new Cesium.VelocityOrientationProperty(positionProperty),
                    billboard: {
                        image: App.SATELLITE_ICON,
                        scale: 0.6,
                        heightReference: Cesium.HeightReference.NONE,  // 绝对高度，不贴地
                    },
                    // 星下点光尾迹（最近 10 分钟）
                    path: {
                        leadTime: 0,
                        trailTime: 86400,       // 24 小时尾迹
                        resolution: 5,         // 每 5 秒一个采样点
                        material: color,
                        width: 2,
                    },
                    label: {
                        text: target.name,
                        font: "13px sans-serif",
                        fillColor: color,
                        outlineColor: Cesium.Color.BLACK,
                        outlineWidth: 2,
                        style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                        verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                        pixelOffset: new Cesium.Cartesian2(0, -24),
                        showBackground: true,
                        backgroundColor: Cesium.Color.BLACK.withAlpha(0.6),
                    },
                    // 追踪时相机偏移量（右后方俯视）
                    viewFrom: new Cesium.Cartesian3(-800, 50, 300),
                    description: createDescription(target),
                };
            } catch (e) {
                // Cesium 版本兼容降级 → 简单光点
                console.error("[标绘] 卫星 entity 创建失败:", e);
                entityOpts = {
                    id: "sat-" + target.id,
                    name: target.name,
                    position: Cesium.Cartesian3.fromDegrees(lng, lat, altM),
                    point: {
                        pixelSize: 8,
                        color: color,
                        outlineColor: Cesium.Color.WHITE,
                        outlineWidth: 1,
                    },
                    label: {
                        text: target.name,
                        font: "13px sans-serif",
                        fillColor: color,
                    },
                    description: createDescription(target),
                };
            }

        // ---- 地面目标实体 ----
        } else {
            console.log("[标绘] 创建地面 entity, id=" + target.id + " name=" + target.name);
            entityOpts = {
                id: "target-" + target.id,
                name: target.name,
                // 地面目标高度固定为 0（贴地）
                position: Cesium.Cartesian3.fromDegrees(lng, lat, 0),
                // 半透明圆形标记（半径 20km）
                ellipse: {
                    semiMinorAxis: 20000,
                    semiMajorAxis: 20000,
                    height: 0,
                    material: color.withAlpha(0.25),
                    outline: true,
                    outlineColor: color,
                    outlineWidth: 2,
                },
                label: {
                    text: target.name,
                    font: "13px sans-serif",
                    fillColor: color,
                    outlineColor: Cesium.Color.BLACK,
                    outlineWidth: 2,
                    style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                    verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                    pixelOffset: new Cesium.Cartesian2(0, -20),
                    showBackground: true,
                    backgroundColor: Cesium.Color.BLACK.withAlpha(0.6),
                },
                description: createDescription(target),
            };
        }

        // 注册 entity 并记录初始时间戳
        var entity = App.viewer.entities.add(entityOpts);
        var record = {
            entity: entity,
            positionProperty: positionProperty,
            typeIdx: dtype,
            lastSeen: Date.now()
        };
        App.targetEntities[target.id] = record;
        // 卫星：初始化波束可视化
        if (isSat) updateBeamForSatellite(target, record);
        return App.targetEntities[target.id];
    }

    /**
     * 更新目标 entity 的位置和描述信息
     *   卫星/飞机/舰船：向 SampledPositionProperty 追加新采样点
     *   地面目标：直接设置 entity.position
     *   同时重置"数据超时冻结"定时器
     *
     * @param {Object} data   — App.targetEntities 中的记录
     * @param {Object} target — WebSocket 目标数据
     */
    function updateEntityPosition(data, target) {
        var lng  = parseFloat(target.lng);
        var lat  = parseFloat(target.lat);
        var altM = (target.alt ? parseFloat(target.alt) : 0) * 1000;

        if (data.positionProperty) {
            // 收到新数据 → 恢复外推（如果之前被冻结）
            if (data.positionProperty.forwardExtrapolationType !== Cesium.ExtrapolationType.EXTRAPOLATE) {
                data.positionProperty.forwardExtrapolationType = Cesium.ExtrapolationType.EXTRAPOLATE;
            }
            data.positionProperty.addSample(Cesium.JulianDate.now(),
                Cesium.Cartesian3.fromDegrees(lng, lat, altM));
        } else {
            data.entity.position = Cesium.Cartesian3.fromDegrees(lng, lat, altM);
        }

        data.entity.description = createDescription(target);
        data.lastSeen = Date.now();

        // 重置冻结定时器：若 N 秒内无新数据，自动冻结位置
        if (data._freezeTimer) clearTimeout(data._freezeTimer);
        data._freezeTimer = setTimeout(function () {
            if (data.positionProperty) {
                data.positionProperty.forwardExtrapolationType = Cesium.ExtrapolationType.HOLD;
            }
            data._freezeTimer = null;
        }, FREEZE_DELAY_MS);

        // 更新波束可视化
        updateBeamForSatellite(target, data);

        // 更新辐射源标绘
        updateRadiationMarkers(target, data);
    }

    // ═══════════════════════════════════════════════════
    //  辐射源标绘（地球上标注 + 与卫星连线）
    // ═══════════════════════════════════════════════════
    function updateRadiationMarkers(target, record) {
        // 仅卫星存在辐射源连线
        var dtype = (target.deviceType != null) ? target.deviceType : target.typeIdx;
        if (dtype !== 2) { clearRadiationMarkers(record); return; }

        var rads = target.radiations;
        if (!rads || !Array.isArray(rads)) {
            clearRadiationMarkers(record);
            return;
        }

        var color = App.TARGET_COLORS[(target.id - 1) % App.TARGET_COLORS.length];
        var newCount = rads.length;
        var entries = record._radEntries || [];

        // ── 数量不一致 → 删多余或补不足 ──
        if (entries.length !== newCount) {
            var viewer = App.viewer;

            // 删除多余的
            while (entries.length > newCount) {
                var removed = entries.pop();
                if (removed.lineEntity) viewer.entities.remove(removed.lineEntity);
                if (removed.entity) viewer.entities.remove(removed.entity);
            }

            // 创建不足的
            while (entries.length < newCount) {
                var pp = new Cesium.SampledPositionProperty();
                pp.forwardExtrapolationType = Cesium.ExtrapolationType.EXTRAPOLATE;

                var ptEntity = viewer.entities.add({
                    position: pp,
                    point: {
                        pixelSize: 6,
                        color: color,
                        outlineColor: Cesium.Color.WHITE,
                        outlineWidth: 1,
                        disableDepthTestDistance: Number.POSITIVE_INFINITY
                    },
                    disableDepthTestDistance: Number.POSITIVE_INFINITY
                });

                // 连线（CallbackProperty 实时跟随卫星位置）
                var lineEntity = viewer.entities.add({
                    polyline: {
                        positions: new Cesium.CallbackProperty(function () {
                            if (!record.positionProperty) return [];
                            var satPos = record.positionProperty.getValue(App.viewer.clock.currentTime);
                            if (!Cesium.defined(satPos)) return [];
                            var radPos = pp.getValue(App.viewer.clock.currentTime);
                            if (!Cesium.defined(radPos)) return [satPos, satPos];
                            return [satPos, radPos];
                        }, false),
                        width: 1,
                        material: color.withAlpha(0.5),
                        disableDepthTestDistance: Number.POSITIVE_INFINITY
                    },
                    disableDepthTestDistance: Number.POSITIVE_INFINITY
                });

                entries.push({
                    entity: ptEntity,
                    positionProperty: pp,
                    lineEntity: lineEntity
                });
            }

            record._radEntries = entries;
        }

        // ── 更新位置（高度暂时固定 5km） ──
        var now = Cesium.JulianDate.now();
        for (var i = 0; i < newCount; i++) {
            var r = rads[i];
            var rLng = parseFloat(r.lng) || 0;
            var rLat = parseFloat(r.lat) || 0;
            entries[i].positionProperty.addSample(now,
                Cesium.Cartesian3.fromDegrees(rLng, rLat, 5000));
        }
    }

    /** 清除某实体的所有辐射源标绘 */
    function clearRadiationMarkers(record) {
        var entries = record._radEntries;
        if (!entries) return;
        var viewer = App.viewer;
        for (var i = 0; i < entries.length; i++) {
            if (entries[i].lineEntity) viewer.entities.remove(entries[i].lineEntity);
            if (entries[i].entity) viewer.entities.remove(entries[i].entity);
        }
        record._radEntries = null;
    }

    // ============================================================
    //  波束可视化（卫星 BeamFlag=1 时）
    //  使用 CylinderGeometry Primitive 渲染真 3D 圆锥
    // ============================================================
    var _beamStartTimes = {};

    function removeBeamPrimitive(record) {
        record._beamRemoved = true;  // 阻止 preRender 回调重新创建
        if (record._beamPrim) {
            if (!record._beamPrim.isDestroyed || !record._beamPrim.isDestroyed()) {
                App.viewer.scene.primitives.remove(record._beamPrim);
            }
            record._beamPrim = null;
        }
        if (record._beamListener) {
            App.viewer.scene.preRender.removeEventListener(record._beamListener);
            record._beamListener = null;
        }
        if (record._beamTid) delete _beamStartTimes[record._beamTid];
    }

    function getScanAzimuth(rec, now) {
        if (!rec._beamScan) return rec._beamAz || 0;
        var ss = rec._beamSs || -30, se = rec._beamSe || 30, sp = rec._beamSp || 10;
        if (!_beamStartTimes[rec._beamTid]) _beamStartTimes[rec._beamTid] = Cesium.JulianDate.clone(now);
        var el = Cesium.JulianDate.secondsDifference(now, _beamStartTimes[rec._beamTid]);
        var r2 = se - ss;
        var ph = (el * sp) % (r2 * 2);
        if (ph > r2) ph = r2 * 2 - ph;
        return ss + ph;
    }

    /** 构建圆锥的模型矩阵（使用场景时间确保与卫星位置同步） */
    function buildConeMatrix(rec, time) {
        if (!rec || !rec.positionProperty) return null;
        var satPos = rec.positionProperty.getValue(time);
        if (!Cesium.defined(satPos)) return null;
        var carto = Cesium.Cartographic.fromCartesian(satPos);
        var lng = Cesium.Math.toDegrees(carto.longitude);
        var lat = Cesium.Math.toDegrees(carto.latitude);
        var altM = carto.height;

        var az    = getScanAzimuth(rec, time);
        var el    = rec._beamEl  || 0;
        var maxR  = rec._beamRange || 100000;
        var nearR = rec._beamNear  || 0;
        var len   = maxR - Math.max(nearR, 0);

        // ENU 方向向量
        var azRad = Cesium.Math.toRadians(az);
        var elRad = Cesium.Math.toRadians(el);
        var enuDir = new Cesium.Cartesian3(
            Math.cos(elRad) * Math.sin(azRad),
            Math.cos(elRad) * Math.cos(azRad),
            Math.sin(elRad)
        );

        // ENU → ECEF 矩阵
        var enuToEcef = Cesium.Transforms.eastNorthUpToFixedFrame(
            Cesium.Cartesian3.fromDegrees(lng, lat, altM));

        // 将 ENU 方向转为 ECEF 方向
        var ecefDir = Cesium.Matrix4.multiplyByPointAsVector(enuToEcef, enuDir, new Cesium.Cartesian3());

        // 旋转：将 Z 轴对齐到 ecefDir
        var cross = Cesium.Cartesian3.cross(Cesium.Cartesian3.UNIT_Z, ecefDir, new Cesium.Cartesian3());
        var dot = Cesium.Cartesian3.dot(Cesium.Cartesian3.UNIT_Z, ecefDir);
        var rotQuat = new Cesium.Quaternion(cross.x, cross.y, cross.z, dot + 1);
        Cesium.Quaternion.normalize(rotQuat, rotQuat);

        // 圆柱中心位置 = 卫星 + 方向 * (nearR + len/2)
        var offset = Math.max(nearR, 0) + len / 2;
        var center = new Cesium.Cartesian3(
            satPos.x + ecefDir.x * offset,
            satPos.y + ecefDir.y * offset,
            satPos.z + ecefDir.z * offset
        );

        return Cesium.Matrix4.fromTranslationQuaternionRotationScale(
            center, rotQuat, new Cesium.Cartesian3(1, 1, 1));
    }

    function updateBeamForSatellite(target, record) {
        var dtype = (target.deviceType != null) ? target.deviceType : target.typeIdx;
        if (dtype !== 2) return;  // 仅卫星
        if (!target.BeamFlag) { removeBeamPrimitive(record); return; }

        // 清除删除标记，允许重新渲染
        record._beamRemoved = false;

        record._beamAz    = parseFloat(target.azimuth)  || 0;
        record._beamEl    = parseFloat(target.elevation)|| 0;
        record._beamHbw   = parseFloat(target.horizontalBeamWidth) || 10;
        record._beamVbw   = parseFloat(target.verticalBeamWidth)   || 10;
        record._beamRange = parseFloat(target.range)     || 100000;
        record._beamNear  = parseFloat(target.nearRange) || 0;
        record._beamScan  = target.enableScan === 1;
        record._beamSs    = parseFloat(target.scanStart) || -30;
        record._beamSe    = parseFloat(target.scanEnd)   || 30;
        record._beamSp    = parseFloat(target.scanSpeed) || 10;
        record._beamTid   = target.id;
        var color = App.TARGET_COLORS[(target.id - 1) % App.TARGET_COLORS.length];

        if (!record._beamPrim) {
            var len = Math.max(record._beamRange - Math.max(record._beamNear, 0), 1000);
            var hbwRad = Cesium.Math.toRadians(record._beamHbw / 2);
            var baseR = Math.max(Math.tan(hbwRad) * record._beamRange, 100);

            var geom = new Cesium.CylinderGeometry({
                length: len,
                topRadius: baseR,
                bottomRadius: 0
            });
            var appearance = new Cesium.MaterialAppearance({
                material: Cesium.Material.fromType('Color', { color: color.withAlpha(0.15) }),
                translucent: true,
                closed: false
            });
            record._beamPrim = App.viewer.scene.primitives.add(new Cesium.Primitive({
                geometryInstances: new Cesium.GeometryInstance({
                    geometry: geom,
                    modelMatrix: buildConeMatrix(record, Cesium.JulianDate.now()) || Cesium.Matrix4.IDENTITY
                }),
                appearance: appearance,
                asynchronous: false,
                show: (record.entity && record.entity.show !== false)
            }));

            // 每帧重建 Primitive（使用场景时间确保与卫星位置同步）
            var self = record;
            record._beamListener = App.viewer.scene.preRender.addEventListener(function (scene, time) {
                if (self._beamRemoved) return;  // 已被 removeBeamPrimitive 标记，不再重建
                var mat = buildConeMatrix(self, time);
                if (!mat) return;
                var l = Math.max(self._beamRange - Math.max(self._beamNear, 0), 1000);
                var r = Math.max(Math.tan(Cesium.Math.toRadians(self._beamHbw / 2)) * self._beamRange, 100);
                // 移除旧的，创建新的
                if (self._beamPrim && !self._beamPrim.isDestroyed()) {
                    App.viewer.scene.primitives.remove(self._beamPrim);
                }
                self._beamPrim = App.viewer.scene.primitives.add(new Cesium.Primitive({
                    geometryInstances: new Cesium.GeometryInstance({
                        geometry: new Cesium.CylinderGeometry({ length: l, topRadius: r, bottomRadius: 0 }),
                        modelMatrix: mat
                    }),
                    appearance: appearance,
                    asynchronous: false,
                    show: (self.entity && self.entity.show !== false)
                }));
            });
        }
    }

    // ============================================================
    // 公开接口 — 由 websocket.js 调用
    // ============================================================

    /**
     * 处理一批 WebSocket 目标数据
     *   1. 创建/更新活跃目标的标绘
     *   2. 检查超时未更新的目标并销毁
     *   3. 同步数据到底部表格
     *
     * @param {Array} targets — JSON 解析后的目标数组
     */
    App.handleTargetData = function (targets) {
        var now = Date.now();
        console.log("[标绘] 收到 " + targets.length + " 个目标");

        // ---- 步骤 1：更新活跃目标 ----
        targets.forEach(function (t) {
            var data = getOrCreateEntity(t);  // 首次 → 创建，已有 → 返回
            updateEntityPosition(data, t);    // 更新位置 + 刷新 lastSeen
            // 存储详情供右侧面板显示
            if (typeof App.updateTargetDetail === "function") {
                App.updateTargetDetail(t);
            }
        });

        // ---- 步骤 2：超时销毁 ----
        // 遍历所有已标绘目标，检查距离 lastSeen 是否超过该类型的超时阈值
        Object.keys(App.targetEntities).forEach(function (id) {
            var data = App.targetEntities[id];
            if (!data) return;

            var elapsed = (now - data.lastSeen) / 1000;   // 距上次更新的秒数
            var timeout = getTimeout(data.typeIdx);        // 该类型的超时阈值

            if (elapsed > timeout) {
                console.log("[销毁] id=" + id +
                    " typeIdx=" + data.typeIdx +
                    " 已超时 " + elapsed.toFixed(0) + "s (阈值 " + timeout + "s)");
                // 清理波束 + 辐射源
                removeBeamPrimitive(data);
                clearRadiationMarkers(data);
                delete _beamStartTimes[id];
                App.viewer.entities.remove(data.entity);
                delete _beamStartTimes[id];
                delete App.targetEntities[id];
            }
        });

        // ---- 步骤 3：从 targetDetails 汇总所有活跃目标到底部表格 ----
        App.allTargets = [];
        var tgtIds = Object.keys(App.targetEntities);
        for (var ti = 0; ti < tgtIds.length; ti++) {
            var tid = tgtIds[ti];
            if (App.targetDetails[tid]) {
                App.allTargets.push(App.targetDetails[tid]);
            }
        }
        if (typeof App.updateTargetTable === "function") {
            App.updateTargetTable();
        }
    };

    /**
     * 立即移除指定实体及其航迹
     */
    App.handleRemoveEntity = function (id) {
        var data = App.targetEntities[id];
        if (data) {
            console.log("[移除] id=" + id + " 清除实体及航迹");
            removeBeamPrimitive(data);
            clearRadiationMarkers(data);
            App.viewer.entities.remove(data.entity);
            delete _beamStartTimes[id];
            delete App.targetEntities[id];
        }
        if (App.allTargets) {
            App.allTargets = App.allTargets.filter(function (t) { return t.id != id; });
        }
        if (typeof App.updateTargetTable === "function") {
            App.updateTargetTable();
        }
    };

    /**
     * 控制实体显隐（不停止数据流）
     * @param {number} id
     * @param {boolean} visible
     */
    App.handleSetVisible = function (id, visible) {
        var data = App.targetEntities[id];
        if (data && data.entity) {
            data.entity.show = visible;
            // 同步波束 Primitive 显隐
            if (data._beamPrim && !data._beamPrim.isDestroyed()) {
                data._beamPrim.show = visible;
            }
            console.log("[显隐] id=" + id + (visible ? " 显示" : " 隐藏"));
        }
    };

})();
