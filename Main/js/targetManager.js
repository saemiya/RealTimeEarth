/* ========================================
   targetManager.js — 卫星详情 + 类型管理 + 点击选择
   ======================================== */
var App = window.App || {};
(function () {
    App.selectedTargetId = null;
    App._clickHandlerInstalled = false;
    App.satTypeVisibility = {};
    App._followLastSatPos = null;
    App._followCameraOffset = null;
    App._followTargetCameraPosition = null;
    App._stableFollowEnabled = false;

    function installClickHandler() {
        if (App._clickHandlerInstalled || !App.viewer) return;
        App._clickHandlerInstalled = true;
        var h = new Cesium.ScreenSpaceEventHandler(App.viewer.scene.canvas);
        h.setInputAction(function (click) {
            var p = App.viewer.scene.pick(click.position);
            if (!Cesium.defined(p)) return;
            if (App.selectRadiationSourceFromPick && App.selectRadiationSourceFromPick(p)) return;
            // 点云拾取
            if (p.primitive && p.id != null && App._satData && App._satData[p.id]) {
                var id = p.id;
                if (App.selectedTargetId === id) { App.closeDetail(); return; }
                App.selectSatelliteOnGlobe(id);
                return;
            }
            // Entity 拾取
            if (p.id && p.id.id) {
                var eid = p.id.id || "";
                if (eid.indexOf("sat-") === 0) {
                    var tid = parseInt(eid.replace("sat-", ""), 10);
                    if (!isNaN(tid)) {
                        if (App.selectedTargetId === tid) { App.closeDetail(); return; }
                        App.selectSatelliteOnGlobe(tid);
                    }
                }
            }
        }, Cesium.ScreenSpaceEventType.LEFT_CLICK);
    }

    App.selectSatelliteOnGlobe = function (id) {
        // 点击卫星时立即停止自转
        if (typeof App._stopAutoRotation === "function") App._stopAutoRotation();
        if (typeof App._resetAutoRotationIdle === "function") App._resetAutoRotationIdle();

        if (App.selectedTargetId !== null && App.selectedTargetId !== id) {
            var prev = App.targetEntities && App.targetEntities[App.selectedTargetId];
            if (prev && prev._isModelMode && typeof App.downgradeSatelliteToPoint === "function")
                App.downgradeSatelliteToPoint(App.selectedTargetId);
        }
        App.selectedTargetId = id;
        App._stableFollowEnabled = false;
        App._followCameraOffset = null;
        App._followLastSatPos = null;
        App.showDetail(id);

        var sd = App._satData && App._satData[id];
        var rec = App.targetEntities && App.targetEntities[id];
        if (sd && App.viewer) {
            var satPos = sd.pos;
            if (Cesium.defined(satPos)) {
                var carto = Cesium.Cartographic.fromCartesian(satPos);
                var lookDist = Math.max(carto.height * 0.3, 8000);
                var dir = Cesium.Cartesian3.normalize(satPos, new Cesium.Cartesian3());
                var dest = Cesium.Cartesian3.add(satPos, Cesium.Cartesian3.multiplyByScalar(dir, lookDist, new Cesium.Cartesian3()), new Cesium.Cartesian3());
                var lookDir = Cesium.Cartesian3.negate(dir, new Cesium.Cartesian3());
                var upVec = Cesium.Cartesian3.normalize(Cesium.Cartesian3.cross(Cesium.Cartesian3.cross(dir, Cesium.Cartesian3.UNIT_Z, new Cesium.Cartesian3()), dir, new Cesium.Cartesian3()), new Cesium.Cartesian3());
                App.viewer.camera.flyTo({
                    destination: dest, orientation: { direction: lookDir, up: upVec },
                    duration: 1.5, easingFunction: Cesium.EasingFunction.QUADRATIC_IN_OUT,
                    complete: function () {
                        try { if (typeof App.upgradeSatelliteToModel === "function") App.upgradeSatelliteToModel(id); }
                        catch (e) { console.warn("[升级] 失败:", e); }
                    }
                });
            }
        }
    };

    App.closeDetail = function () {
        App.selectedTargetId = null;
        App._followLastSatPos = null;
        App._followCameraOffset = null;
        App._stableFollowEnabled = false;
        var panel = document.getElementById("detailPanel");
        if (panel) panel.style.display = "none";
    };

    App.untrackAndResetCamera = function () {
        App._followLastSatPos = null;
        App._followCameraOffset = null;
        App._stableFollowEnabled = false;
        if (App.selectedTargetId !== null) {
            var rec = App.targetEntities && App.targetEntities[App.selectedTargetId];
            if (rec && rec._isModelMode && typeof App.downgradeSatelliteToPoint === "function")
                App.downgradeSatelliteToPoint(App.selectedTargetId);
        }
        App.selectedTargetId = null;
        if (App.viewer) {
            App.viewer.camera.flyTo({
                destination: Cesium.Cartesian3.fromDegrees(-74.0, 24.0, App.DEFAULT_CAMERA_HEIGHT),
                orientation: { heading: 0, pitch: Cesium.Math.toRadians(-90), roll: 0 },
                duration: 1.0,
                complete: function () {
                    if (typeof App._restartRotationAfterReset === "function") {
                        App._restartRotationAfterReset();
                    }
                }
            });
        }
    };

    function resetView() {
        if (App.selectedTargetId != null) {
            var rec = App.targetEntities && App.targetEntities[App.selectedTargetId];
            if (rec && rec._isModelMode && typeof App.downgradeSatelliteToPoint === "function")
                App.downgradeSatelliteToPoint(App.selectedTargetId);
        }
        App.selectedTargetId = null;
        App._followLastSatPos = null;
        App._followCameraOffset = null;
        App._stableFollowEnabled = false;
        if (App.viewer) {
            App.viewer.camera.flyTo({
                destination: Cesium.Cartesian3.fromDegrees(-74.0, 24.0, App.DEFAULT_CAMERA_HEIGHT),
                orientation: { heading: 0, pitch: Cesium.Math.toRadians(-90), roll: 0 }, duration: 1.0,
                complete: function () {
                    if (typeof App._restartRotationAfterReset === "function") {
                        App._restartRotationAfterReset();
                    }
                }
            });
        }
    }
    App.resetCameraView = resetView;

    // ---- 详情面板 ----
    App.showDetail = function (id) {
        var panel = document.getElementById("detailPanel"), title = document.getElementById("detailTitle"), content = document.getElementById("detailContent");
        if (!panel || !title || !content) return;

        // 优先使用前端缓存数据（完整 42000+ 条），避免后端 DB 10000 条限制导致 404
        var sd = App._satData && App._satData[id];
        if (sd && sd._targetData) {
            renderDetail(sd._targetData);
            return;
        }

        // 前端无数据时回退到后端查询
        title.textContent = "加载中...";
        content.innerHTML = '<div style="color:#888;padding:20px;text-align:center;">⏳ 查询中...</div>';
        panel.style.display = "flex";
        var xhr = new XMLHttpRequest();
        xhr.open("GET", "/api/satellite?id=" + id, true);
        xhr.timeout = 5000;
        xhr.onload = function () {
            if (xhr.status === 200) {
                try {
                    var resp = JSON.parse(xhr.responseText);
                    if (resp.status === "ok" && resp.satellite) renderDetail(resp.satellite);
                    else content.innerHTML = '<div style="color:#ef5350;padding:20px;">❌ 未找到 #' + id + '</div>';
                } catch (e) { content.innerHTML = '<div style="color:#ef5350;padding:20px;">❌ 解析失败</div>'; }
            } else content.innerHTML = '<div style="color:#ef5350;padding:20px;">❌ HTTP ' + xhr.status + '</div>';
        };
        xhr.onerror = function () { content.innerHTML = '<div style="color:#ef5350;padding:20px;">❌ 后端未连接</div>'; };
        xhr.ontimeout = function () { content.innerHTML = '<div style="color:#ef5350;padding:20px;">⏱ 超时</div>'; };
        xhr.send();
    };

    function renderDetail(t) {
        var panel = document.getElementById("detailPanel"), title = document.getElementById("detailTitle"), content = document.getElementById("detailContent");
        if (!panel || !title || !content) return;
        title.textContent = (t.alias || t.name || ("NORAD-" + (t.noradId || t.id))) + " — " + (t.type || t.missionPurpose || "");
        var OBJ = { 0:"未知", 1:"有效载荷", 2:"火箭体", 3:"碎片", 4:"任务相关", 5:"未标识", 6:"空间站" };
        var ORB = { 0:"LEO", 1:"MEO", 2:"GEO", 3:"HEO", 4:"IGSO", 5:"SSO", 6:"Molniya" };
        var rows = [
            ["---标识符---",""],["NORAD ID",t.noradId||t.id],["COSPAR",(t.cosparYear?t.cosparYear+"-"+("000"+t.cosparLaunchNo).slice(-3)+(t.cosparPart||""):"--")],["别名",t.alias||"--"],["数据来源",["未知","TLE","雷达","光学","多源融合","仿真","外部"][t.source]||"--"],["置信度",t.confidence!=null?t.confidence+"%":"--"],
            ["---轨道数据---",""],["轨道类型",ORB[t.orbitType]||"--"],["半长轴",t.semiMajorAxis?parseFloat(t.semiMajorAxis).toFixed(2)+" km":"--"],["偏心率",t.eccentricity!=null?parseFloat(t.eccentricity).toFixed(7):"--"],["倾角",t.inclination!=null?parseFloat(t.inclination).toFixed(4)+"°":"--"],["近地点",t.perigeeAlt?parseFloat(t.perigeeAlt).toFixed(2)+" km":"--"],["远地点",t.apogeeAlt?parseFloat(t.apogeeAlt).toFixed(2)+" km":"--"],["周期",t.period?(parseInt(t.period)/60).toFixed(1)+" min":"--"],["速率",t.velocity?parseFloat(t.velocity).toFixed(1)+" m/s":"--"],["位置",parseFloat(t.lat).toFixed(4)+"°, "+parseFloat(t.lng).toFixed(4)+"°"],["高度",t.alt?parseFloat(t.alt).toFixed(2)+" km":"--"],
            ["---对象信息---",""],["对象类型",OBJ[t.objectType]||"--"],["任务状态",["未知","在轨运行","已离轨","失效","待机","机动中","再入"][t.missionStatus]||"--"],["运载工具",t.launchVehicle||"--"],["RCS",t.radarCrossSection!=null?parseFloat(t.radarCrossSection).toFixed(2)+" m²":"--"],
            ["---任务数据---",""],["运营方",t.missionOwner||"--"],["任务用途",t.type||t.missionPurpose||"--"],["起飞质量",t.launchMass?t.launchMass+" kg":"--"],["载荷质量",t.payloadMass?t.payloadMass+" kg":"--"],["设计寿命",t.designLife?t.designLife+" 月":"--"],
            ["---星座---",""],["星座",t.constellation||"--"],["槽位",t.constellationSlot||"--"],["角色",["通用","主星","备份星","组网星","试验星"][t.constellationRole]||"--"]
        ];
        var html = '<table class="detail-table">';
        for (var i = 0; i < rows.length; i++) {
            var isH = rows[i][0].indexOf("---") === 0;
            html += '<tr class="' + (isH ? 'detail-section' : '') + '"><td class="dt-label">' + rows[i][0] + '</td><td class="dt-value">' + rows[i][1] + '</td></tr>';
        }
        html += '</table>';
        content.innerHTML = html;
        panel.style.display = "flex";
    }

    // ---- 类型管理 ----
    App.updateSatTypeList = function () {
        var typeSet = {};
        var ids = Object.keys(App._satData || {});
        for (var i = 0; i < ids.length; i++) {
            var sd = App._satData[ids[i]];
            if (sd && sd._satType) typeSet[sd._satType] = true;
        }
        var types = Object.keys(typeSet);
        for (var j = 0; j < types.length; j++) {
            if (!App.satTypeVisibility[types[j]]) App.satTypeVisibility[types[j]] = { visible: true, orbitVisible: false };
        }
        renderSatTypeListPanel(types);
    };

    App.toggleSatType = function (type) {
        var cfg = App.satTypeVisibility[type]; if (!cfg) return;
        cfg.visible = !cfg.visible;
        // 仅控制卫星点位显隐
        var ids = Object.keys(App._satData || {});
        for (var i = 0; i < ids.length; i++) {
            var sd = App._satData[ids[i]];
            if (sd && sd._satType === type) {
                if (sd.point) sd.point.show = cfg.visible;
            }
        }
        var eids = Object.keys(App.targetEntities || {});
        for (var j = 0; j < eids.length; j++) {
            var rec = App.targetEntities[eids[j]];
            if (rec && rec._satType === type) {
                rec.entity.show = cfg.visible;
            }
        }
        // 隐藏卫星时同步隐藏轨道；显示卫星时不动轨道（由用户手动点击轨道按钮开启）
        if (!cfg.visible) {
            var prim = App._orbitPrimitives && App._orbitPrimitives[type];
            if (prim && !prim.isDestroyed()) { prim.show = false; }
            var ids2 = Object.keys(App._satData || {});
            for (var k = 0; k < ids2.length; k++) {
                var sdh = App._satData[ids2[k]];
                if (sdh && sdh._satType === type && sdh._orbitLine) sdh._orbitLine.show = false;
            }
            var eids2 = Object.keys(App.targetEntities || {});
            for (var m = 0; m < eids2.length; m++) {
                var rech = App.targetEntities[eids2[m]];
                if (rech && rech._satType === type) {
                    if (rech._orbitLine) rech._orbitLine.show = false;
                }
            }
        }
        renderSatTypeListPanel(Object.keys(App.satTypeVisibility));
    };

    // 轨道环 Primitive 显隐控制（已简化为直接切换 show 属性）
    // 轨道环已合并为每类型 1 个 Primitive（见 targetPlot.js buildOrbitPrimitiveForType）
    App._orbitBatchTimer = null;
    App._orbitBatchCancel = false;

    // ★ 轨道/波束显示安全上限（与 targetPlot.js 保持一致）
    var MAX_SATS_FOR_ORBIT = 5000;
    App._beamPendingShow = {};  // { type: true } — 用户请求过显示但 Primitive 尚未就绪

    App.toggleBeamForType = function (type) {
        var cfg = App.satTypeVisibility[type]; if (!cfg) return;

        // 翻转轨道可见状态（注意：这是轨道 orbitVisible，不是波束 beam）
        cfg.orbitVisible = !cfg.orbitVisible;

        if (cfg.orbitVisible) {
            // ── 显示：取消之前的操作 ──
            App._orbitBatchCancel = true;
            if (App._orbitBatchTimer) { clearTimeout(App._orbitBatchTimer); App._orbitBatchTimer = null; }

            // ★ 安全检查：统计该类型卫星数量
            var typeCount = 0;
            var ids = Object.keys(App._satData || {});
            for (var i = 0; i < ids.length; i++) {
                var sdx = App._satData[ids[i]];
                if (sdx && sdx._satType === type) typeCount++;
            }

            if (typeCount > MAX_SATS_FOR_ORBIT) {
                App.showToast("⚠️ 该类型卫星数 (" + typeCount + ") 超过安全上限 (" + MAX_SATS_FOR_ORBIT
                    + ")，批量轨道环已禁用。请点击单颗卫星查看其轨道。", "warning");
                cfg.orbitVisible = false;
                renderSatTypeListPanel(Object.keys(App.satTypeVisibility));
                return;
            }

            var prim = App._orbitPrimitives && App._orbitPrimitives[type];

            // ★ 'pending' → Worker 正在异步计算中，记录请求，就绪后自动显示
            if (prim === 'pending') {
                App._beamPendingShow[type] = true;
                App.showToast("⏳ 轨道环正在后台生成，就绪后自动显示...", "info");
                // 保持 cfg.orbitVisible = true，不翻转回去
                renderSatTypeListPanel(Object.keys(App.satTypeVisibility));
                return;
            }

            // ★ null → 构建已完成但无数据（已由 buildOrbitPrimitiveForType 明确标记）
            if (prim === null) {
                if (typeCount > 0) {
                    App.showToast("⚠️ 该类型卫星过多或缺少轨道参数，仅支持单颗卫星轨道查看", "warning");
                } else {
                    App.showToast("⏳ 暂无该类型卫星数据", "info");
                }
                cfg.orbitVisible = false;
                renderSatTypeListPanel(Object.keys(App.satTypeVisibility));
                return;
            }

            // ★ undefined → 预创建尚未到达此类型，记录请求
            // Build this type on demand when global pre-create has not reached it.
            if (!prim) {
                App._beamPendingShow[type] = true;
                cfg.orbitVisible = true;
                if (App._orbitPrimitives) App._orbitPrimitives[type] = 'pending';
                if (typeof App._buildOrbitPrimitiveForType === 'function') {
                    App._buildOrbitPrimitiveForType(type);
                    App.showToast("轨道环正在生成，就绪后自动显示...", "info");
                } else {
                    App.showToast("轨道生成模块尚未就绪", "warning");
                    cfg.orbitVisible = false;
                }
                renderSatTypeListPanel(Object.keys(App.satTypeVisibility));
                return;
            }

            if (prim.isDestroyed()) {
                App._beamPendingShow[type] = true;
                App._orbitPrimitives[type] = 'pending';
                cfg.orbitVisible = true;
                renderSatTypeListPanel(Object.keys(App.satTypeVisibility));
                if (typeof App._buildOrbitPrimitiveForType === 'function') {
                    App._buildOrbitPrimitiveForType(type);
                }
                return;
            }

            // 瞬间显示：仅当卫星类型可见时才显示轨道
            var satVisible = cfg.visible !== false;
            prim.show = satVisible;
            if (App.viewer && App.viewer.scene) App.viewer.scene.requestRender();

            // 同时显示第 2 层：选中卫星的高分辨率轨道环（Entity 方式）
            if (satVisible) {
                var idsShow = Object.keys(App._satData || {});
                for (var m = 0; m < idsShow.length; m++) {
                    var sdShow = App._satData[idsShow[m]];
                    if (sdShow && sdShow._satType === type && sdShow._orbitLine) {
                        sdShow._orbitLine.show = true;
                    }
                }
                var eidsShow = Object.keys(App.targetEntities || {});
                for (var n = 0; n < eidsShow.length; n++) {
                    var recShow = App.targetEntities[eidsShow[n]];
                    if (recShow && recShow._satType === type) {
                        if (recShow._orbitLine) recShow._orbitLine.show = true;
                    }
                }
            }

            // 统计轨道数量用于提示
            var count = prim._orbitCount || 0;
            App.showToast("轨道显示完成 (" + count + " 条)", "success");
            renderSatTypeListPanel(Object.keys(App.satTypeVisibility));

        } else {
            // ── 隐藏：瞬间全部隐藏 ──
            App._orbitBatchCancel = true;
            if (App._orbitBatchTimer) { clearTimeout(App._orbitBatchTimer); App._orbitBatchTimer = null; }

            // 清除待处理的显示请求（如果 Worker 尚未完成构建）
            if (App._beamPendingShow && App._beamPendingShow[type]) {
                delete App._beamPendingShow[type];
            }

            var primHide = App._orbitPrimitives && App._orbitPrimitives[type];
            if (primHide && !primHide.isDestroyed()) {
                primHide.show = false;
            }

            // 同时隐藏第 2 层：选中卫星的高分辨率轨道环（Entity 方式）
            var ids2 = Object.keys(App._satData || {});
            for (var j = 0; j < ids2.length; j++) {
                var sd2 = App._satData[ids2[j]];
                if (sd2 && sd2._satType === type && sd2._orbitLine) {
                    sd2._orbitLine.show = false;
                }
            }
            var eids = Object.keys(App.targetEntities || {});
            for (var k = 0; k < eids.length; k++) {
                var recHide = App.targetEntities[eids[k]];
                if (recHide && recHide._satType === type) {
                    if (recHide._orbitLine) recHide._orbitLine.show = false;
                }
            }
            renderSatTypeListPanel(Object.keys(App.satTypeVisibility));
        }
    };

    // 全部显示/隐藏 合并按钮
    App.toggleAllSatTypes = function () {
        var types = Object.keys(App.satTypeVisibility);
        var allVisible = true;
        for (var i = 0; i < types.length; i++) {
            if (!App.satTypeVisibility[types[i]].visible) { allVisible = false; break; }
        }
        var btn = document.getElementById("btnToggleAllSat");
        if (allVisible) {
            App.hideAllSatTypes();
            if (btn) { btn.textContent = "🙈"; btn.title = "全部显示"; }
        } else {
            App.showAllSatTypes();
            if (btn) { btn.textContent = "👁"; btn.title = "全部隐藏"; }
        }
    };

    App.showAllSatTypes = function () {
        App.updateSatTypeList();
        var types = Object.keys(App.satTypeVisibility);
        for (var i = 0; i < types.length; i++) App.satTypeVisibility[types[i]].visible = true;
        if (App._satPoints) {
            var pts = App._satPoints;
            for (var j = 0; j < pts.length; j++) pts.get(j).show = true;
        }
        var eids = Object.keys(App.targetEntities || {});
        for (var k = 0; k < eids.length; k++) {
            var rec = App.targetEntities[eids[k]];
            if (rec && rec.typeIdx === 2 && rec.entity) rec.entity.show = true;
        }
        // 仅显示卫星点位，不自动显示轨道（轨道需手动点击开启）
        renderSatTypeListPanel(Object.keys(App.satTypeVisibility));
    };

    App.hideAllSatTypes = function () {
        App.updateSatTypeList();
        var types = Object.keys(App.satTypeVisibility);
        for (var i = 0; i < types.length; i++) App.satTypeVisibility[types[i]].visible = false;
        // 直接遍历 PointPrimitiveCollection（最可靠）
        if (App._satPoints) {
            var pts = App._satPoints;
            for (var j = 0; j < pts.length; j++) pts.get(j).show = false;
        }
        // 同时清理残留的 Entity 卫星
        var eids = Object.keys(App.targetEntities || {});
        for (var k = 0; k < eids.length; k++) {
            var rec = App.targetEntities[eids[k]];
            if (rec && rec.typeIdx === 2 && rec.entity) rec.entity.show = false;
        }
        // 隐藏所有类型的轨道环 Primitive
        for (var t = 0; t < types.length; t++) {
            var prim = App._orbitPrimitives && App._orbitPrimitives[types[t]];
            if (prim && !prim.isDestroyed()) {
                prim.show = false;
            }
        }
        // 清除所有待处理的显示请求
        App._beamPendingShow = {};
        renderSatTypeListPanel(Object.keys(App.satTypeVisibility));
    };

    function getTypeColor(type) {
        if (App.SAT_TYPE_COLORS && App.SAT_TYPE_COLORS[type]) return App.SAT_TYPE_COLORS[type];
        return Cesium.Color.fromCssColorString("#4488FF");
    }

    function renderSatTypeListPanel(types) {
        var body = document.getElementById("satTypeListBody");
        if (!body) return;
        if (!types || types.length === 0) { body.innerHTML = '<div class="sp-empty">暂无卫星类型</div>'; return; }
        var counts = {};
        var ids = Object.keys(App._satData || {});
        for (var i = 0; i < ids.length; i++) {
            var sd = App._satData[ids[i]];
            if (sd && sd._satType) counts[sd._satType] = (counts[sd._satType] || 0) + 1;
        }
        var html = "";
        for (var j = 0; j < types.length; j++) {
            var t = types[j], cfg = App.satTypeVisibility[t] || { visible: true, orbitVisible: false };
            var eyeIcon = cfg.visible ? "👁" : "👁‍🗨", beamIcon = cfg.orbitVisible ? "📡" : "📡";
            html += '<div class="stl-row' + (cfg.visible ? '' : ' stl-hidden') + '">';
            var ch = "#4488FF";
            if (App.SAT_TYPE_COLORS && App.SAT_TYPE_COLORS[t]) ch = App.SAT_TYPE_COLORS[t].toCssColorString();
            html += '<span class="stl-color" style="background:' + ch + '"></span>';
            html += '<span class="stl-name" title="' + t + '">' + t + ' (' + (counts[t] || 0) + ')</span>';
            html += '<button class="stl-toggle' + (cfg.visible ? ' active' : '') + '" onclick="App.toggleSatType(\'' + t.replace(/'/g, "\\'") + '\')">' + eyeIcon + '</button>';
            html += '<button class="stl-toggle' + (cfg.orbitVisible ? ' active' : '') + '" onclick="App.toggleBeamForType(\'' + t.replace(/'/g, "\\'") + '\')">' + beamIcon + '</button>';
            html += '</div>';
        }
        body.innerHTML = html;
    }

    // ============================================================
    //  星座类型控制（与卫星类型控制并行，按 constellation 字段分组）
    // ============================================================
    App.constellationVisibility = {};

    App.updateConstellationList = function () {
        var conSet = {};
        var ids = Object.keys(App._satData || {});
        for (var i = 0; i < ids.length; i++) {
            var sd = App._satData[ids[i]];
            var td = sd && sd._targetData;
            if (td && td.constellation) conSet[td.constellation] = true;
        }
        var types = Object.keys(conSet);
        for (var j = 0; j < types.length; j++) {
            if (!App.constellationVisibility[types[j]])
                App.constellationVisibility[types[j]] = { visible: true, orbitVisible: false };
        }
        renderConstellationPanel(types);
    };

    App.toggleConstellation = function (con) {
        var cfg = App.constellationVisibility[con]; if (!cfg) return;
        cfg.visible = !cfg.visible;
        var ids = Object.keys(App._satData || {});
        for (var i = 0; i < ids.length; i++) {
            var sd = App._satData[ids[i]];
            var td = sd && sd._targetData;
            if (td && td.constellation === con) {
                if (sd.point) sd.point.show = cfg.visible;
            }
        }
        var eids = Object.keys(App.targetEntities || {});
        for (var j = 0; j < eids.length; j++) {
            var rec = App.targetEntities[eids[j]];
            if (rec && rec._targetData && rec._targetData.constellation === con) {
                rec.entity.show = cfg.visible;
            }
        }
        if (!cfg.visible) {
            // 隐藏星座时同步隐藏轨道 Primitive
            var primC = App._orbitPrimitives && App._orbitPrimitives[con];
            if (primC && !primC.isDestroyed()) { primC.show = false; }
            // 隐藏该星座卫星的独立轨道环
            var ids2 = Object.keys(App._satData || {});
            for (var k = 0; k < ids2.length; k++) {
                var sdh = App._satData[ids2[k]];
                var tdh = sdh && sdh._targetData;
                if (tdh && tdh.constellation === con && sdh._orbitLine) sdh._orbitLine.show = false;
            }
            var eids2 = Object.keys(App.targetEntities || {});
            for (var m = 0; m < eids2.length; m++) {
                var rech = App.targetEntities[eids2[m]];
                if (rech && rech._targetData && rech._targetData.constellation === con) {
                    if (rech._orbitLine) rech._orbitLine.show = false;
                }
            }
        }
        renderConstellationPanel(Object.keys(App.constellationVisibility));
    };

    App.toggleOrbitForConstellation = function (con) {
        var cfg = App.constellationVisibility[con]; if (!cfg) return;
        cfg.orbitVisible = !cfg.orbitVisible;

        // 第 1 层：合并轨道环 Primitive（星座名与类型名相同，如"星链"）
        var prim = App._orbitPrimitives && App._orbitPrimitives[con];
        if (prim && !prim.isDestroyed()) {
            prim.show = cfg.orbitVisible;
        }

        // 第 2 层：选中卫星的高分辨率轨道环
        var ids = Object.keys(App._satData || {});
        for (var i = 0; i < ids.length; i++) {
            var sd = App._satData[ids[i]];
            var td = sd && sd._targetData;
            if (td && td.constellation === con && sd._orbitLine) {
                sd._orbitLine.show = cfg.orbitVisible;
            }
        }
        var eids = Object.keys(App.targetEntities || {});
        for (var j = 0; j < eids.length; j++) {
            var rec = App.targetEntities[eids[j]];
            if (rec && rec._targetData && rec._targetData.constellation === con) {
                if (rec._orbitLine) rec._orbitLine.show = cfg.orbitVisible;
            }
        }
        renderConstellationPanel(Object.keys(App.constellationVisibility));
    };

    App.toggleAllConstellations = function () {
        var types = Object.keys(App.constellationVisibility);
        var allVisible = true;
        for (var i = 0; i < types.length; i++) {
            if (!App.constellationVisibility[types[i]].visible) { allVisible = false; break; }
        }
        var btn = document.getElementById("btnToggleAllCon");
        if (allVisible) {
            App.hideAllConstellations();
            if (btn) { btn.textContent = "🙈"; btn.title = "全部显示"; }
        } else {
            App.showAllConstellations();
            if (btn) { btn.textContent = "👁"; btn.title = "全部隐藏"; }
        }
    };

    App.showAllConstellations = function () {
        App.updateConstellationList();
        var types = Object.keys(App.constellationVisibility);
        for (var i = 0; i < types.length; i++) App.constellationVisibility[types[i]].visible = true;
        var ids = Object.keys(App._satData || {});
        for (var j = 0; j < ids.length; j++) {
            var sd = App._satData[ids[j]];
            var td = sd && sd._targetData;
            if (td && td.constellation && sd.point) sd.point.show = true;
        }
        renderConstellationPanel(Object.keys(App.constellationVisibility));
    };

    App.hideAllConstellations = function () {
        App.updateConstellationList();
        var types = Object.keys(App.constellationVisibility);
        for (var i = 0; i < types.length; i++) App.constellationVisibility[types[i]].visible = false;
        var ids = Object.keys(App._satData || {});
        for (var j = 0; j < ids.length; j++) {
            var sd = App._satData[ids[j]];
            var td = sd && sd._targetData;
            if (td && td.constellation && sd.point) sd.point.show = false;
            if (sd && sd._orbitLine) sd._orbitLine.show = false;
        }
        // 隐藏所有星座对应的轨道 Primitive
        for (var k = 0; k < types.length; k++) {
            var prim = App._orbitPrimitives && App._orbitPrimitives[types[k]];
            if (prim && !prim.isDestroyed()) { prim.show = false; }
        }
        renderConstellationPanel(Object.keys(App.constellationVisibility));
    };

    function renderConstellationPanel(types) {
        var body = document.getElementById("constellationBody");
        if (!body) return;
        if (!types || types.length === 0) { body.innerHTML = '<div class="sp-empty">暂无星座数据</div>'; return; }
        var counts = {};
        var ids = Object.keys(App._satData || {});
        for (var i = 0; i < ids.length; i++) {
            var sd = App._satData[ids[i]];
            var td = sd && sd._targetData;
            if (td && td.constellation) counts[td.constellation] = (counts[td.constellation] || 0) + 1;
        }
        var html = "";
        for (var j = 0; j < types.length; j++) {
            var t = types[j], cfg = App.constellationVisibility[t] || { visible: true, orbitVisible: false };
            var eyeIcon = cfg.visible ? "👁" : "👁‍🗨";
            var orbitIcon = cfg.orbitVisible ? "📡" : "📡";
            // 星座也用同样的颜色取色逻辑
            var ch = "#4488FF";
            if (App.SAT_TYPE_COLORS && App.SAT_TYPE_COLORS[t]) ch = App.SAT_TYPE_COLORS[t].toCssColorString();
            html += '<div class="stl-row' + (cfg.visible ? '' : ' stl-hidden') + '">';
            html += '<span class="stl-color" style="background:' + ch + '"></span>';
            html += '<span class="stl-name" title="' + t + '">' + t + ' (' + (counts[t] || 0) + ')</span>';
            html += '<button class="stl-toggle' + (cfg.visible ? ' active' : '') + '" onclick="App.toggleConstellation(\'' + t.replace(/'/g, "\\'") + '\')">' + eyeIcon + '</button>';
            html += '<button class="stl-toggle' + (cfg.orbitVisible ? ' active' : '') + '" onclick="App.toggleOrbitForConstellation(\'' + t.replace(/'/g, "\\'") + '\')">' + orbitIcon + '</button>';
            html += '</div>';
        }
        body.innerHTML = html;
    }

    // ★ 诊断星座数据
    App._debugConstellation = function () {
        var ids = Object.keys(App._satData || {});
        var lines = ["=== 星座诊断 (" + ids.length + " 颗卫星) ==="];
        var conCount = {}, typeCount = {}, conSat = 0;
        for (var i = 0; i < ids.length; i++) {
            var td = App._satData[ids[i]]._targetData;
            if (!td) continue;
            var t = td.type || td.missionPurpose || "未分类";
            typeCount[t] = (typeCount[t] || 0) + 1;
            if (td.constellation) {
                conCount[td.constellation] = (conCount[td.constellation] || 0) + 1;
                conSat++;
            }
        }
        lines.push("有星座字段的卫星: " + conSat + " / " + ids.length);
        lines.push("--- 星座分布 ---");
        var cons = Object.keys(conCount).sort(function(a,b){return conCount[b]-conCount[a];});
        for (var j = 0; j < cons.length; j++) {
            lines.push(cons[j] + ": " + conCount[cons[j]]);
        }
        if (cons.length === 0) lines.push("(无)");
        lines.push("--- 类型分布(前10) ---");
        var types = Object.keys(typeCount).sort(function(a,b){return typeCount[b]-typeCount[a];});
        for (var k = 0; k < Math.min(types.length, 10); k++) {
            lines.push(types[k] + ": " + typeCount[types[k]]);
        }
        // 弹窗显示
        var panel = document.getElementById("detailPanel");
        var title = document.getElementById("detailTitle");
        var content = document.getElementById("detailContent");
        if (panel && content) {
            if (title) title.textContent = "🔧 星座诊断";
            content.innerHTML = '<pre style="color:#fff;font-size:14px;line-height:1.6;padding:10px;">' + lines.join("\n") + '</pre>';
            panel.style.display = "flex";
        }
    };

    // 星座面板兜底刷新（OMM 流式导入完成后也会触发）
    setTimeout(function () { if (typeof App.updateConstellationList === "function") App.updateConstellationList(); }, 8000);
    setTimeout(function () { if (typeof App.updateConstellationList === "function") App.updateConstellationList(); }, 15000);

    setTimeout(function () {
        if (App.viewer) { installClickHandler(); installHoverHandler(); }
        else setTimeout(arguments.callee, 500);
    }, 2000);

    // ============================================================
    //  卫星悬浮高亮 + 浮动标牌
    // ============================================================
    var _hoveredSatId = null;
    var _hoverOriginals = {};   // { pixelSize, color, outlineColor, outlineWidth }
    var _hoverTooltip = null;
    var _hoverThrottle = 0;

    // 国家代码 → 国旗 emoji（Unicode Regional Indicator）
    function countryFlag(code) {
        var map = {
            "US": "🇺🇸", "USA": "🇺🇸", "RUS": "🇷🇺", "CN": "🇨🇳", "CHN": "🇨🇳",
            "GB": "🇬🇧", "UK": "🇬🇧", "FR": "🇫🇷", "FRA": "🇫🇷", "DE": "🇩🇪", "GER": "🇩🇪",
            "JP": "🇯🇵", "JPN": "🇯🇵", "IN": "🇮🇳", "IND": "🇮🇳", "CA": "🇨🇦", "CAN": "🇨🇦",
            "IT": "🇮🇹", "ITA": "🇮🇹", "BR": "🇧🇷", "BRA": "🇧🇷", "AU": "🇦🇺", "AUS": "🇦🇺",
            "KR": "🇰🇷", "KOR": "🇰🇷", "ES": "🇪🇸", "ESP": "🇪🇸", "EU": "🇪🇺",
            "IL": "🇮🇱", "ISR": "🇮🇱", "IR": "🇮🇷", "IRN": "🇮🇷",
            "KP": "🇰🇵", "PRK": "🇰🇵", "TW": "🇹🇼", "TWN": "🇹🇼",
            "LU": "🇱🇺", "LUX": "🇱🇺", "AE": "🇦🇪", "ARE": "🇦🇪",
            "SA": "🇸🇦", "SAU": "🇸🇦", "TR": "🇹🇷", "TUR": "🇹🇷",
            "PK": "🇵🇰", "PAK": "🇵🇰", "NG": "🇳🇬", "NGA": "🇳🇬",
            "ZA": "🇿🇦", "ZAF": "🇿🇦", "EG": "🇪🇬", "EGY": "🇪🇬",
            "AR": "🇦🇷", "ARG": "🇦🇷", "MX": "🇲🇽", "MEX": "🇲🇽",
            "NO": "🇳🇴", "NOR": "🇳🇴", "SE": "🇸🇪", "SWE": "🇸🇪",
            "FI": "🇫🇮", "FIN": "🇫🇮", "DK": "🇩🇰", "DNK": "🇩🇰",
            "NL": "🇳🇱", "NLD": "🇳🇱", "BE": "🇧🇪", "BEL": "🇧🇪",
            "CH": "🇨🇭", "CHE": "🇨🇭", "AT": "🇦🇹", "AUT": "🇦🇹",
            "PL": "🇵🇱", "POL": "🇵🇱", "UA": "🇺🇦", "UKR": "🇺🇦",
            "CZ": "🇨🇿", "CZE": "🇨🇿", "PT": "🇵🇹", "PRT": "🇵🇹",
            "GR": "🇬🇷", "GRC": "🇬🇷", "NZ": "🇳🇿", "NZL": "🇳🇿",
            "SG": "🇸🇬", "SGP": "🇸🇬", "MY": "🇲🇾", "MYS": "🇲🇾",
            "TH": "🇹🇭", "THA": "🇹🇭", "VN": "🇻🇳", "VNM": "🇻🇳",
            "ID": "🇮🇩", "IDN": "🇮🇩", "PH": "🇵🇭", "PHL": "🇵🇭",
            "CL": "🇨🇱", "CHL": "🇨🇱", "PE": "🇵🇪", "PER": "🇵🇪",
            "CO": "🇨🇴", "COL": "🇨🇴", "MA": "🇲🇦", "MAR": "🇲🇦",
            "DZ": "🇩🇿", "DZA": "🇩🇿", "KZ": "🇰🇿", "KAZ": "🇰🇿",
        };
        if (!code) return "🏳️";
        var c = (typeof code === "number") ? String(code) : code.toUpperCase();
        return map[c] || map[c.substring(0, 2)] || "🛰️";
    }

    // 从卫星名称推断国籍
    function inferCountry(td) {
        if (!td) return "";
        var name = (td.alias || td.name || td.objectId || "").toUpperCase();
        var owner = (td.missionOwner || "").toUpperCase();
        var all = name + " " + owner;
        // 按名称关键词匹配
        var kw = [
            ["STARLINK","US"], ["BEIDOU","CN"], ["GPS","US"], ["GLONASS","RUS"],
            ["GALILEO","EU"], ["IRIDIUM","US"], ["ONEWEB","GB"], ["YAOGAN","CN"],
            ["FENGYUN","CN"], ["CBERS","CN"], ["GAOFEN","CN"], ["SHIYAN","CN"],
            ["TIANHUI","CN"], ["ZIYUAN","CN"], ["HAIYANG","CN"], ["KUAFU","CN"],
            ["NAVSTAR","US"], ["DSP","US"], ["MILSTAR","US"], ["MUOS","US"],
            ["COSMOS","RUS"], ["GORIZONT","RUS"], ["EXPRESS","RUS"], ["YAMAL","RUS"],
            ["INTELSAT","LU"], ["SES","LU"], ["ASTRA","LU"], ["EUTELSAT","FR"],
            ["INMARSAT","GB"], ["HOTBIRD","FR"], ["TURKSAT","TR"], ["ARABSAT","SA"],
            ["NILESAT","EG"], ["INSAT","IN"], ["GSAT","IN"], ["KOREASAT","KR"],
            ["JCSAT","JP"], ["OPTUS","AU"], ["TELSTAR","CA"], ["ANIK","CA"],
            ["NIMIQ","CA"], ["ECHOSTAR","US"], ["DIRECTV","US"], ["VIASAT","US"],
            ["HISPASAT","ES"], ["AMAZONAS","BR"], ["STARONE","BR"],
            ["ALCOMSAT","DZ"], ["ANGOSAT","AO"], ["NIGCOMSAT","NG"],
            ["RASCOM","MU"], ["BELINTERSAT","BY"],
        ];
        for (var i = 0; i < kw.length; i++) {
            if (all.indexOf(kw[i][0]) >= 0) return kw[i][1];
        }
        return "";
    }

    function getFlag(td) {
        return countryFlag(inferCountry(td));
    }

    function createHoverTooltip() {
        if (_hoverTooltip) return;
        _hoverTooltip = document.createElement("div");
        _hoverTooltip.id = "satHoverTip";
        _hoverTooltip.style.cssText =
            "display:none;position:fixed;z-index:9999;pointer-events:none;" +
            "background:rgba(0,0,0,0.88);color:#fff;padding:8px 12px;border-radius:6px;" +
            "font-family:'Microsoft YaHei',sans-serif;font-size:17px;line-height:1.8;" +
            "border:1px solid rgba(255,255,255,0.25);white-space:nowrap;box-shadow:0 4px 12px rgba(0,0,0,0.5);";
        document.body.appendChild(_hoverTooltip);
    }

    function launchYearFromTarget(td) {
        if (!td) return "--";
        var year = td.cosparYear || td.launchYear || "";
        if (!year && td.launchDate) {
            var mDate = String(td.launchDate).match(/\d{4}/);
            if (mDate) year = mDate[0];
        }
        if (!year) {
            var objectId = td.objectId || td.internationalDesignator || td.cosparId || "";
            var mId = String(objectId).match(/^(\d{2}|\d{4})/);
            if (mId) year = mId[1];
        }
        if (!year) return "--";
        year = String(year);
        if (year.length === 2) {
            var yy = parseInt(year, 10);
            if (!isNaN(yy)) year = String(yy >= 57 ? 1900 + yy : 2000 + yy);
        }
        return year;
    }

    function updateHoverTooltip(x, y, td, id) {
        if (!_hoverTooltip) createHoverTooltip();
        var country = inferCountry(td);
        var name = td.alias || td.name || ("NORAD-" + id);
        var noradId = td.noradId || id;
        var launchYear = launchYearFromTarget(td);

        var flagHtml = country
            ? '<img src="/flags/' + country.toLowerCase() + '.png" ' +
              'style="width:24px;height:16px;vertical-align:middle;margin-right:6px;" ' +
              'onerror="this.replaceWith(document.createTextNode(\'' + countryFlag(country) + '\'))">'
            : '<span style="font-size:18px;">🛰️</span>';

        _hoverTooltip.innerHTML =
            '<div>' + flagHtml +
            '<span style="font-weight:bold;vertical-align:middle;">' + name + '</span></div>' +
            '<div style="color:#aaa;">NORAD: <span style="color:#4fc3f7;">' + noradId + '</span></div>' +
            '<div style="color:#aaa;">发射年份: <span style="color:#ffa726;">' + launchYear + '</span></div>';
        _hoverTooltip.style.left = (x + 20) + "px";
        _hoverTooltip.style.top = (y - 10) + "px";
        _hoverTooltip.style.display = "block";
    }

    function hideHoverTooltip() {
        if (_hoverTooltip) _hoverTooltip.style.display = "none";
    }

    function installHoverHandler() {
        createHoverTooltip();
        var h = new Cesium.ScreenSpaceEventHandler(App.viewer.scene.canvas);
        h.setInputAction(function (move) {
            // 节流：每 80ms 处理一次
            var now = Date.now();
            if (now - _hoverThrottle < 80) return;
            _hoverThrottle = now;

            var p = App.viewer.scene.pick(move.endPosition);
            var newId = null;

            // 点云拾取
            if (Cesium.defined(p) && p.primitive && p.id != null && App._satData && App._satData[p.id]) {
                newId = p.id;
            }

            // 离开旧卫星 → 还原
            if (_hoveredSatId !== null && _hoveredSatId !== newId) {
                var oldSd = App._satData[_hoveredSatId];
                var oldPt = oldSd && oldSd.point;
                if (oldPt && _hoverOriginals.pixelSize !== undefined) {
                    oldPt.pixelSize = _hoverOriginals.pixelSize;
                    oldPt.color = new Cesium.Color(_hoverOriginals.r, _hoverOriginals.g, _hoverOriginals.b, _hoverOriginals.a);
                    oldPt.outlineColor = new Cesium.Color(_hoverOriginals.oR, _hoverOriginals.oG, _hoverOriginals.oB, _hoverOriginals.oA);
                    oldPt.outlineWidth = _hoverOriginals.outlineWidth;
                }
                // 移除悬浮轨道
                if (oldSd && oldSd._hoverOrbit) {
                    if (typeof App._removeOrbitEntity === "function") App._removeOrbitEntity(oldSd._hoverOrbit);
                    oldSd._hoverOrbit = null;
                }
                _hoveredSatId = null;
                _hoverOriginals = {};
                hideHoverTooltip();
            }

            // 进入新卫星 → 高亮
            if (newId !== null && newId !== _hoveredSatId) {
                var sd = App._satData[newId];
                var pt = sd && sd.point;
                if (pt) {
                    _hoveredSatId = newId;
                    _hoverOriginals = {
                        pixelSize: pt.pixelSize,
                        r: pt.color.red, g: pt.color.green, b: pt.color.blue, a: pt.color.alpha,
                        oR: pt.outlineColor ? pt.outlineColor.red : 1,
                        oG: pt.outlineColor ? pt.outlineColor.green : 1,
                        oB: pt.outlineColor ? pt.outlineColor.blue : 1,
                        oA: pt.outlineColor ? pt.outlineColor.alpha : 1,
                        outlineWidth: pt.outlineWidth || 0
                    };
                    pt.pixelSize = 14;
                    pt.outlineColor = Cesium.Color.WHITE;
                    pt.outlineWidth = 3;
                    // 提亮颜色（手动插值，不依赖 Color.lerp）
                    pt.color = new Cesium.Color(
                        pt.color.red + (1 - pt.color.red) * 0.5,
                        pt.color.green + (1 - pt.color.green) * 0.5,
                        pt.color.blue + (1 - pt.color.blue) * 0.5,
                        1.0
                    );

                    var td = sd._targetData || {};
                    updateHoverTooltip(move.endPosition.x, move.endPosition.y, td, newId);

                    // 显示悬浮轨道环
                    if (td && td.semiMajorAxis && td.eccentricity != null && td.inclination != null) {
                        if (!sd._hoverOrbit && typeof App._computeOrbitPositions === "function") {
                            try {
                                var orbitPts = App._computeOrbitPositions(td, false); // 高分辨率 72步
                                var orbitColor = sd.color || Cesium.Color.fromCssColorString("#4488FF");
                                sd._hoverOrbit = App.viewer.entities.add({
                                    polyline: {
                                        positions: orbitPts,
                                        material: orbitColor.withAlpha(0.5),
                                        width: 2,
                                        clampToGround: false
                                    },
                                    show: true
                                });
                            } catch (e) { /* skip */ }
                        } else if (sd._hoverOrbit) {
                            sd._hoverOrbit.show = true;
                        }
                    }
                }
            }

            // 仍在同一卫星上 → 更新位置
            if (_hoveredSatId !== null && newId === _hoveredSatId) {
                updateHoverTooltip(move.endPosition.x, move.endPosition.y,
                    App._satData[_hoveredSatId]._targetData || {}, _hoveredSatId);
            }
        }, Cesium.ScreenSpaceEventType.MOUSE_MOVE);
    }
})();
