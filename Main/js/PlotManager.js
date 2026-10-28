/* ========================================
   PlotManager.js — 标绘数据管理（左侧面板）

   职责：
     1. 记录所有标绘实体（点/线/面/圆/标签/测距/测面积）
     2. 左侧面板 UI：列表显示 + 显隐 + 删除 + 重命名
     3. JSON 导出/导入（保存/加载点迹）
     4. 与 app.js 协同：代替原 _drawingEntities 数组

   用法：
     App.plotMgr = new PlotManager(App.viewer);
     App.plotMgr.add({type:"point", entity:..., positions:[...], name:"点1", style:{...}});
     App.plotMgr.exportJSON();  // → JSON 字符串
   ======================================== */

var App = window.App || {};

(function () {

    /**
     * @param {Cesium.Viewer} viewer
     */
    function PlotManager(viewer) {
        this._viewer = viewer;
        this._plots = [];         // { id, type, name, entity, positions, style, visible }
        this._nextId = 1;
        this._panelReady = false;
        this._initPanel();
    }

    // ═══════════════════════════════════════════════════
    //  左侧面板初始化
    // ═══════════════════════════════════════════════════
    PlotManager.prototype._initPanel = function () {
        var self = this;
        var timer = setInterval(function () {
            var container = document.getElementById("plotMgrList");
            if (!container) return;
            clearInterval(timer);
            self._panelReady = true;
            self._bindPanelEvents();  // 只绑定一次（事件委托，innerHTML 变化不丢失）
            self._renderPanel();
        }, 100);
    };

    PlotManager.prototype._renderPanel = function () {
        var list = document.getElementById("plotMgrList");
        if (!list) return;
        var html = "";

        if (this._plots.length === 0) {
            html = '<div class="pm-empty">暂无标绘</div>';
        } else {
            // 按类型分组
            var groups = {
                "点标绘":   { types: ["point", "label"], items: [] },
                "线标绘":   { types: ["polyline", "measure"], items: [] },
                "面标绘":   { types: ["polygon", "circle", "measureArea"], items: [] }
            };

            var matched = {};
            for (var i = 0; i < this._plots.length; i++) {
                var p = this._plots[i];
                var found = false;
                for (var gk in groups) {
                    if (groups[gk].types.indexOf(p.type) >= 0) {
                        groups[gk].items.push(p);
                        matched[i] = true;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    if (!groups["其他"]) groups["其他"] = { types: [], items: [] };
                    groups["其他"].items.push(p);
                }
            }

            for (var gk in groups) {
                if (groups[gk].items.length === 0) continue;
                html += '<div class="pm-cat">' + gk + '</div>';
                for (var j = 0; j < groups[gk].items.length; j++) {
                    var p = groups[gk].items[j];
                    var checked = p.visible ? " checked" : "";
                    var color = (p.style && p.style.color) ? p.style.color : "#4fc3f7";
                    html += '<div class="pm-item">' +
                        '<input type="checkbox" data-action="toggle" data-id="' + p.id + '"' + checked + '>' +
                        '<span class="pm-color" data-action="color" data-id="' + p.id + '" style="background:' + color + ';" title="双击修改颜色"></span>' +
                        '<span class="pm-name" title="' + (p.name || "") + '">' + (p.name || "未命名") + '</span>' +
                        '<button class="pm-del" data-action="delete" data-id="' + p.id + '" title="删除">✕</button>' +
                        '</div>';
                }
            }
        }
        list.innerHTML = html;
    };

    PlotManager.prototype._bindPanelEvents = function () {
        var self = this;
        var list = document.getElementById("plotMgrList");
        if (!list || self._eventsBound) return;
        self._eventsBound = true;

        list.addEventListener("click", function (e) {
            var btn = e.target.closest("[data-action]");
            if (!btn) return;
            var id = parseInt(btn.dataset.id);
            if (btn.dataset.action === "toggle") {
                self.toggleVisibility(id);
            } else if (btn.dataset.action === "delete") {
                self.remove(id);
            }
        });

        // 复选框变化
        list.addEventListener("change", function (e) {
            var cb = e.target.closest("[data-action='toggle']");
            if (!cb) return;
            var id = parseInt(cb.dataset.id);
            self.toggleVisibility(id);
        });

        // 双击项目 → 标绘属性设置（名称 + 颜色）
        list.addEventListener("dblclick", function (e) {
            console.log("[PlotManager] dblclick fired, target:", e.target.tagName, e.target.className);
            var item = e.target.closest(".pm-item");
            if (!item) return;
            var cb = item.querySelector("[data-action='toggle']");
            if (!cb) return;
            var id = parseInt(cb.dataset.id);
            var plot = self._findById(id);
            if (!plot) return;
            self._showPropertiesDialog(id, plot);
        });
    };

    PlotManager.prototype._findById = function (id) {
        for (var i = 0; i < this._plots.length; i++) {
            if (this._plots[i].id === id) return this._plots[i];
        }
        return null;
    };

    // ═══════════════════════════════════════════════════
    //  CRUD 操作
    // ═══════════════════════════════════════════════════

    /**
     * 添加标绘记录
     * @param {Object} opts — { type, entity, name, positions:[{lng,lat,alt}], style:{...} }
     * @returns {number} id
     */
    PlotManager.prototype.add = function (opts) {
        var id = this._nextId++;
        // 自动注入 eyeOffset，确保近地时实体不被地形遮挡
        if (opts.entity && !opts.entity.eyeOffset) {
            opts.entity.eyeOffset = new Cesium.ConstantProperty(new Cesium.Cartesian3(0, 0, -10));
        }
        this._plots.push({
            id: id,
            type: opts.type || "unknown",
            name: opts.name || (opts.type || "标绘") + " " + id,
            entity: opts.entity || null,
            geometry: opts.geometry || null,   // cesium-plot-js 几何体
            positions: opts.positions || [],
            style: opts.style || {},
            visible: true
        });
        if (this._panelReady) this._renderPanel();
        return id;
    };

    /** 为军标面板提供只读摘要，避免界面直接访问内部标绘数组。 */
    PlotManager.prototype.listByTypePrefix = function (prefix) {
        return this._plots.filter(function (plot) {
            return plot.type.indexOf(prefix) === 0;
        }).map(function (plot) {
            return { id: plot.id, type: plot.type, name: plot.name };
        });
    };

    /**
     * 删除标绘
     */
    PlotManager.prototype.remove = function (id) {
        var idx = -1;
        for (var i = 0; i < this._plots.length; i++) {
            if (this._plots[i].id === id) { idx = i; break; }
        }
        if (idx < 0) return;
        var plot = this._plots[idx];
        if (plot.geometry && typeof plot.geometry.remove === 'function') {
            plot.geometry.remove();  // cesium-plot-js 移除
        }
        if (plot.entity && this._viewer) {
            this._viewer.entities.remove(plot.entity);
        }
        this._plots.splice(idx, 1);
        if (this._panelReady) this._renderPanel();
    };

    /**
     * 切换显隐
     */
    PlotManager.prototype.toggleVisibility = function (id) {
        var plot = this._findById(id);
        if (!plot) return;
        plot.visible = !plot.visible;
        if (plot.geometry) {
            if (plot.visible && typeof plot.geometry.show === 'function') {
                plot.geometry.show();
            } else if (!plot.visible && typeof plot.geometry.hide === 'function') {
                plot.geometry.hide();
            }
        }
        if (plot.entity) {
            plot.entity.show = plot.visible;
        }
        if (this._panelReady) this._renderPanel();
    };

    /**
     * 重命名
     */
    PlotManager.prototype.rename = function (id, newName) {
        var plot = this._findById(id);
        if (!plot) return;
        plot.name = newName;
        if (plot.entity && plot.entity.label) {
            plot.entity.label.text = newName;
        }
        if (this._panelReady) this._renderPanel();
    };

    // ═══════════════════════════════════════════════════
    //  颜色修改
    // ═══════════════════════════════════════════════════

    /** 八种预设颜色 */
    PlotManager.PRESET_COLORS = [
        { name: "红",  hex: "#ff4444" },
        { name: "橙",  hex: "#ff9100" },
        { name: "黄",  hex: "#ffea00" },
        { name: "绿",  hex: "#66bb6a" },
        { name: "青",  hex: "#4fc3f7" },
        { name: "蓝",  hex: "#448aff" },
        { name: "紫",  hex: "#ab47bc" },
        { name: "白",  hex: "#ffffff" }
    ];

    /**
     * 显示标绘属性设置对话框（名称 + 颜色）
     */
    PlotManager.prototype._showPropertiesDialog = function (id, plot) {
        var self = this;
        // 移除已有弹窗
        var old = document.querySelector(".pm-props-overlay");
        if (old) old.remove();

        var curColor = (plot.style && plot.style.color) ? plot.style.color : "#4fc3f7";
        var colors = PlotManager.PRESET_COLORS;

        // ── 遮罩 ──
        var overlay = document.createElement("div");
        overlay.className = "pm-props-overlay";

        // ── 对话框 ──
        var dialog = document.createElement("div");
        dialog.className = "pm-props-dialog";

        // 标题
        var header = document.createElement("div");
        header.className = "pm-pp-header";
        header.textContent = "标绘属性设置";
        dialog.appendChild(header);

        // 主体
        var body = document.createElement("div");
        body.className = "pm-pp-body";

        var lblName = document.createElement("label");
        lblName.className = "pm-pp-label";
        lblName.textContent = "名称";
        body.appendChild(lblName);

        var inputName = document.createElement("input");
        inputName.className = "pm-pp-input";
        inputName.type = "text";
        inputName.value = plot.name || "";
        inputName.placeholder = "输入名称";
        body.appendChild(inputName);

        var lblColor = document.createElement("label");
        lblColor.className = "pm-pp-label";
        lblColor.textContent = "颜色";
        body.appendChild(lblColor);

        var swatchesWrap = document.createElement("div");
        swatchesWrap.className = "pm-pp-swatches";

        var selectedColor = curColor;
        for (var i = 0; i < colors.length; i++) {
            var c = colors[i];
            var sw = document.createElement("span");
            sw.className = "pm-pp-swatch" + (c.hex === curColor ? " active" : "");
            sw.style.background = c.hex;
            sw.title = c.name;
            sw.dataset.color = c.hex;
            (function (colorHex) {
                sw.addEventListener("click", function () {
                    selectedColor = colorHex;
                    var all = swatchesWrap.querySelectorAll(".pm-pp-swatch");
                    for (var k = 0; k < all.length; k++) all[k].classList.remove("active");
                    sw.classList.add("active");
                });
            })(c.hex);
            swatchesWrap.appendChild(sw);
        }
        body.appendChild(swatchesWrap);
        dialog.appendChild(body);

        // 底部按钮
        var footer = document.createElement("div");
        footer.className = "pm-pp-footer";

        var btnCancel = document.createElement("button");
        btnCancel.className = "pm-pp-btn pm-pp-cancel";
        btnCancel.textContent = "取消";
        footer.appendChild(btnCancel);

        var btnOk = document.createElement("button");
        btnOk.className = "pm-pp-btn pm-pp-ok";
        btnOk.textContent = "确定";
        footer.appendChild(btnOk);
        dialog.appendChild(footer);

        overlay.appendChild(dialog);
        document.body.appendChild(overlay);

        // ── 关闭逻辑 ──
        function closeDialog() {
            overlay.remove();
            document.removeEventListener("keydown", onKeyDown);
            // 重置相机控制器，防止 Cesium 拖拽状态卡死
            try {
                if (App.viewer && App.viewer.scene && App.viewer.scene.screenSpaceCameraController) {
                    var c = App.viewer.scene.screenSpaceCameraController;
                    c.enableRotate = true; c.enableTilt = true;
                    c.enableZoom = true; c.enableTranslate = true;
                }
            } catch (e) {}
        }

        btnCancel.addEventListener("click", closeDialog);
        btnOk.addEventListener("click", function () {
            var newName = (inputName.value || "").trim();
            if (newName && newName !== plot.name) {
                self.rename(id, newName);
            }
            if (selectedColor !== curColor) {
                self.changeColor(id, selectedColor);
            }
            closeDialog();
        });

        // ESC 关闭
        function onKeyDown(e) {
            if (e.key === "Escape" || e.keyCode === 27) {
                closeDialog();
            }
        }
        document.addEventListener("keydown", onKeyDown);

        // 聚焦输入框
        setTimeout(function () { inputName.focus(); inputName.select(); }, 50);
    };

    /**
     * 修改标绘颜色
     * @param {number} id
     * @param {string} color - CSS 颜色字符串（如 "#ff4444"）
     */
    PlotManager.prototype.changeColor = function (id, color) {
        var plot = this._findById(id);
        if (!plot) return;
        plot.style = plot.style || {};
        plot.style.color = color;

        var cesiumColor = Cesium.Color.fromCssColorString(color);

        // Cesium Entity 颜色更新
        if (plot.entity) {
            if (plot.entity.point) {
                plot.entity.point.color = cesiumColor;
            }
            if (plot.entity.polyline) {
                plot.entity.polyline.material = cesiumColor;
            }
            if (plot.entity.polygon) {
                plot.entity.polygon.material = cesiumColor.withAlpha(plot.style.alpha || 0.3);
                plot.entity.polygon.outlineColor = cesiumColor;
            }
            if (plot.entity.ellipse) {
                plot.entity.ellipse.material = cesiumColor.withAlpha(plot.style.alpha || 0.2);
                plot.entity.ellipse.outlineColor = cesiumColor;
            }
            if (plot.entity.billboard) {
                plot.entity.billboard.color = cesiumColor;
            }
            if (plot.entity.label) {
                plot.entity.label.fillColor = cesiumColor;
            }
        }

        // cesium-plot-js 几何体颜色更新
        if (plot.geometry) {
            try {
                if (plot.geometry.polygonEntity && plot.geometry.polygonEntity.polygon) {
                    plot.geometry.polygonEntity.polygon.material = cesiumColor.withAlpha(0.5);
                }
                if (plot.geometry.outlineEntity && plot.geometry.outlineEntity.polyline) {
                    plot.geometry.outlineEntity.polyline.material = cesiumColor;
                }
                if (plot.geometry.lineEntity && plot.geometry.lineEntity.polyline) {
                    plot.geometry.lineEntity.polyline.material = cesiumColor;
                }
            } catch (e) {
                console.warn("[PlotManager] 军标颜色更新失败:", e);
            }
        }

        if (this._panelReady) this._renderPanel();
    };

    /**
     * 清空全部
     */
    PlotManager.prototype.clearAll = function () {
        for (var i = 0; i < this._plots.length; i++) {
            if (this._plots[i].geometry && typeof this._plots[i].geometry.remove === 'function') {
                this._plots[i].geometry.remove();
            }
            if (this._plots[i].entity && this._viewer) {
                this._viewer.entities.remove(this._plots[i].entity);
            }
        }
        this._plots = [];
        if (this._panelReady) this._renderPanel();
    };

    /**
     * 获取标绘数量
     */
    PlotManager.prototype.count = function () {
        return this._plots.length;
    };

    // ═══════════════════════════════════════════════════
    //  JSON 导出 / 导入
    // ═══════════════════════════════════════════════════

    /**
     * 导出为 JSON 字符串
     */
    PlotManager.prototype.exportJSON = function () {
        var data = {
            version: 1,
            timestamp: new Date().toISOString(),
            plots: []
        };
        for (var i = 0; i < this._plots.length; i++) {
            var p = this._plots[i];
            data.plots.push({
                id: p.id,
                type: p.type,
                name: p.name,
                visible: p.visible,
                positions: p.positions,
                style: p.style
            });
        }
        return JSON.stringify(data, null, 2);
    };

    /**
     * 从 JSON 字符串导入（清空现有标绘并重建）
     */
    PlotManager.prototype.importJSON = function (jsonStr) {
        var data;
        try {
            data = JSON.parse(jsonStr);
        } catch (e) {
            console.error("[PlotManager] JSON 解析失败:", e);
            return false;
        }
        if (!data || !data.plots || !Array.isArray(data.plots)) {
            console.error("[PlotManager] JSON 格式无效");
            return false;
        }

        this.clearAll();
        for (var i = 0; i < data.plots.length; i++) {
            var p = data.plots[i];
            var entity = this._createEntityFromData(p);
            this._plots.push({
                id: this._nextId++,
                type: p.type,
                name: p.name || ("标绘 " + i),
                entity: entity,
                positions: p.positions || [],
                style: p.style || {},
                visible: p.visible !== false
            });
            if (entity && !p.visible) entity.show = false;
        }
        if (this._panelReady) this._renderPanel();
        return true;
    };

    /**
     * 从导入数据重建 Cesium Entity
     */
    PlotManager.prototype._createEntityFromData = function (data) {
        if (!this._viewer) return null;
        var positions = data.positions || [];
        var style = data.style || {};
        var cartesians = positions.map(function (p) {
            return Cesium.Cartesian3.fromDegrees(p.lng, p.lat, p.alt || 0);
        });

        var entity;
        var eyeOff = new Cesium.ConstantProperty(new Cesium.Cartesian3(0, 0, -100));
        // 将位置提升至至少 10m（防止被地球遮挡）
        cartesians = cartesians.map(function(c) {
            var g = Cesium.Cartographic.fromCartesian(c);
            if (g.height < 10) g.height = 10;
            return Cesium.Cartographic.toCartesian(g);
        });
        switch (data.type) {
            case "point":
                entity = this._viewer.entities.add({
                    position: cartesians[0],
                    eyeOffset: eyeOff,
                    disableDepthTestDistance: Number.POSITIVE_INFINITY,
                    point: {
                        pixelSize: style.pixelSize || 12,
                        color: Cesium.Color.fromCssColorString(style.color || "#ff4444"),
                        outlineColor: Cesium.Color.WHITE,
                        outlineWidth: 2,
                        disableDepthTestDistance: Number.POSITIVE_INFINITY
                    },
                    label: {
                        text: data.name || "",
                        font: "16px Microsoft YaHei",
                        fillColor: Cesium.Color.WHITE,
                        style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                        outlineWidth: 2,
                        verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                        pixelOffset: new Cesium.Cartesian2(0, -10),
                        disableDepthTestDistance: Number.POSITIVE_INFINITY
                    }
                });
                break;
            case "polyline":
                entity = this._viewer.entities.add({
                    eyeOffset: eyeOff,
                    polyline: {
                        positions: cartesians,
                        width: style.width || 2,
                        material: Cesium.Color.fromCssColorString(style.color || "#4fc3f7"),
                        disableDepthTestDistance: Number.POSITIVE_INFINITY
                    },
                    disableDepthTestDistance: Number.POSITIVE_INFINITY
                });
                break;
            case "polygon":
                entity = this._viewer.entities.add({
                    eyeOffset: eyeOff,
                    polygon: {
                        hierarchy: cartesians,
                        material: Cesium.Color.fromCssColorString(style.color || "#4fc3f7").withAlpha(style.alpha || 0.3),
                        outline: true,
                        outlineColor: Cesium.Color.fromCssColorString(style.color || "#4fc3f7")
                    },
                    disableDepthTestDistance: Number.POSITIVE_INFINITY
                });
                break;
            case "circle":
                entity = this._viewer.entities.add({
                    position: cartesians[0],
                    eyeOffset: eyeOff,
                    ellipse: {
                        semiMinorAxis: style.radius || 10000,
                        semiMajorAxis: style.radius || 10000,
                        material: Cesium.Color.fromCssColorString(style.color || "#4fc3f7").withAlpha(0.2),
                        outline: true,
                        outlineColor: Cesium.Color.fromCssColorString(style.color || "#4fc3f7")
                    },
                    disableDepthTestDistance: Number.POSITIVE_INFINITY
                });
                break;
            case "label":
                entity = this._viewer.entities.add({
                    position: cartesians[0],
                    eyeOffset: eyeOff,
                    disableDepthTestDistance: Number.POSITIVE_INFINITY,
                    label: {
                        text: data.name || "",
                        font: style.font || "18px Microsoft YaHei",
                        fillColor: Cesium.Color.fromCssColorString(style.color || "#FFFFFF"),
                        style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                        outlineWidth: 2,
                        verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                        pixelOffset: new Cesium.Cartesian2(0, -8),
                        disableDepthTestDistance: Number.POSITIVE_INFINITY
                    }
                });
                break;
            case "measure":
                if (cartesians.length >= 2) {
                    entity = this._viewer.entities.add({
                        eyeOffset: eyeOff,
                        polyline: { positions: cartesians, width: 3, material: Cesium.Color.YELLOW,
                                    disableDepthTestDistance: Number.POSITIVE_INFINITY },
                        disableDepthTestDistance: Number.POSITIVE_INFINITY
                    });
                }
                break;
            case "measureArea":
                if (cartesians.length >= 3) {
                    entity = this._viewer.entities.add({
                        eyeOffset: eyeOff,
                        polygon: {
                            hierarchy: cartesians,
                            material: Cesium.Color.YELLOW.withAlpha(0.15),
                            outline: true,
                            outlineColor: Cesium.Color.YELLOW,
                            outlineWidth: 2
                        },
                        disableDepthTestDistance: Number.POSITIVE_INFINITY
                    });
                }
                break;
        }
        return entity;
    };

    /**
     * 下载 JSON 文件
     */
    PlotManager.prototype.downloadJSON = function () {
        var json = this.exportJSON();
        var blob = new Blob([json], { type: "application/json" });
        var url = URL.createObjectURL(blob);
        var a = document.createElement("a");
        a.href = url;
        a.download = "plots_" + new Date().toISOString().slice(0, 10) + ".json";
        document.body.appendChild(a);
        a.click();
        document.body.removeChild(a);
        URL.revokeObjectURL(url);
    };

    /**
     * 触发文件选择器导入 JSON
     */
    PlotManager.prototype.importFromFile = function () {
        var self = this;
        var input = document.createElement("input");
        input.type = "file";
        input.accept = ".json";
        input.onchange = function () {
            var file = input.files[0];
            if (!file) return;
            var reader = new FileReader();
            reader.onload = function () {
                var ok = self.importJSON(reader.result);
                if (ok) {
                    App.showToast("✅ 标绘数据已导入 (" + self.count() + " 项)", "success");
                } else {
                    App.showToast("❌ 导入失败，JSON 格式无效", "error");
                }
            };
            reader.readAsText(file);
        };
        input.click();
    };

    // ═══════════════════════════════════════════════════
    //  导出到全局
    // ═══════════════════════════════════════════════════
    App.PlotManager = PlotManager;

    // 等待 viewer 就绪后自动初始化
    (function () {
        var timer = setInterval(function () {
            if (!App.viewer) return;
            clearInterval(timer);
            App.plotMgr = new PlotManager(App.viewer);
            console.log("[PlotManager] 标绘管理器已初始化");
        }, 100);
    })();

})();
