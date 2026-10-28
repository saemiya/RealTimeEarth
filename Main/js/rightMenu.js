/* ========================================
   rightMenu.js — 右键菜单（飞至/标记/测距/复制坐标）

   职责：
     1. 在地球上右键时弹出上下文菜单
     2. 显示点击位置的经纬度及高度
     3. 提供四个操作：
        - 🎯 飞到此处：相机飞行到点击位置
        - 📍 添加标记：在地球上放置红色标记点
        - 📏 测量距离：两点间直线距离测量
        - 📋 复制经纬度：复制坐标到剪贴板

   依赖：mapConfig.js（App.viewer）
   产出：无（自绑定 DOM 事件）
   ======================================== */

var App = window.App || {};

(function () {
    // 等待 viewer 就绪（因为脚本按顺序加载，但 mapConfig.js 可能尚未执行完毕）
    var initTimer = setInterval(function () {
        if (!App.viewer) return;
        clearInterval(initTimer);
        setup();
    }, 50);

    function setup() {
        var menu      = document.getElementById("contextMenu");
        var menuCoords = document.getElementById("menuCoords");
        var canvas    = App.viewer.scene.canvas;  // Cesium 画布
        var lastPick  = null;                     // 最近一次右键点击的位置信息

        /**
         * 隐藏右键菜单
         */
        function hideMenu() {
            menu.style.display = "none";
            lastPick = null;
        }

        /**
         * 在指定屏幕位置显示右键菜单
         * @param {number} screenX, screenY — 屏幕像素坐标
         * @param {Cesium.Cartesian3} cartesian — 点击位置（ECEF 坐标）
         */
        function showMenu(screenX, screenY, cartesian) {
            // ECEF → 经纬度
            var cartographic = Cesium.Cartographic.fromCartesian(cartesian);
            var lng = Cesium.Math.toDegrees(cartographic.longitude).toFixed(6);
            var lat = Cesium.Math.toDegrees(cartographic.latitude).toFixed(6);
            var alt = cartographic.height.toFixed(1);

            // 更新坐标显示
            menuCoords.textContent = "经纬度: " + lng + ", " + lat + "  高度: " + alt + "m";

            // 定位菜单
            menu.style.display = "block";
            menu.style.left = screenX + "px";
            menu.style.top  = screenY + "px";

            // 防止溢出屏幕
            var rect = menu.getBoundingClientRect();
            if (rect.right > window.innerWidth)  menu.style.left = (screenX - rect.width) + "px";
            if (rect.bottom > window.innerHeight) menu.style.top  = (screenY - rect.height) + "px";

            // 保存当前选取点
            lastPick = { lng: +lng, lat: +lat, cartesian: cartesian };
        }

        // ---- 右键事件：提取地球坐标并显示菜单 ----
        canvas.addEventListener("contextmenu", function (e) {
            e.preventDefault();
            if (_measuring || _measArea) return;  // 测距/测面积模式不弹出菜单

            var rect = canvas.getBoundingClientRect();
            var x = e.clientX - rect.left;
            var y = e.clientY - rect.top;

            // 射线拾取地球表面坐标
            var cartesian = App.viewer.scene.globe.pick(
                App.viewer.camera.getPickRay(new Cesium.Cartesian2(x, y)),
                App.viewer.scene
            );

            if (Cesium.defined(cartesian)) {
                // 延迟显示，避免右键拖拽（旋转地球）时误触发
                setTimeout(function () {
                    showMenu(e.clientX, e.clientY, cartesian);
                }, 50);
            }
        });

        // ---- 菜单项点击处理 ----
        menu.addEventListener("click", function (e) {
            var item = e.target.closest(".menu-item");
            if (!item || !lastPick) return;

            switch (item.dataset.action) {

                // 🎯 飞到此处
                case "flyTo":
                    App.viewer.camera.flyTo({
                        destination: Cesium.Cartesian3.fromDegrees(lastPick.lng, lastPick.lat, 2000.0),
                        orientation: {
                            heading: 0,
                            pitch: Cesium.Math.toRadians(-45),  // 45° 俯角
                            roll: 0,
                        },
                        duration: 2.0,
                    });
                    break;

                // 📍 添加标记
                case "addMarker":
                    var mk = App.viewer.entities.add({
                        position: Cesium.Cartesian3.fromDegrees(lastPick.lng, lastPick.lat),
                        point: {
                            pixelSize: 12,
                            color: Cesium.Color.fromCssColorString("#ff4444"),
                            outlineColor: Cesium.Color.WHITE,
                            outlineWidth: 2,
                        },
                        label: {
                            text: lastPick.lng.toFixed(4) + ", " + lastPick.lat.toFixed(4),
                            font: "15px Microsoft YaHei",
                            fillColor: Cesium.Color.WHITE,
                            outlineColor: Cesium.Color.BLACK,
                            outlineWidth: 2,
                            style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                            verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                            pixelOffset: new Cesium.Cartesian2(0, -16),
                        },
                    });
                    trackEntity(mk);
                    break;

                // 📏 测量距离（鼠标跟随 + 实时距离）
                case "measure":
                    startMeasure(lastPick);
                    break;

                // 📐 测量面积（多点围栏）
                case "measureArea":
                    startAreaMeasure(lastPick);
                    break;

                // 🗑️ 清空所有标绘（测距线/测面积多边形/标记点）
                case "clearDrawings":
                    clearAllDrawings();
                    break;

                // 📋 复制经纬度到剪贴板
                case "copyCoords":
                    var txt = lastPick.lng + ", " + lastPick.lat;
                    navigator.clipboard.writeText(txt)
                        .then(function () { alert("📋 已复制: " + txt); })
                        .catch(function () {
                            // 降级方案：使用 textarea + execCommand
                            var ta = document.createElement("textarea");
                            ta.value = txt;
                            document.body.appendChild(ta);
                            ta.select();
                            document.execCommand("copy");
                            document.body.removeChild(ta);
                            alert("📋 已复制: " + txt);
                        });
                    break;
            }

            hideMenu();
        });

        // ---- 关闭菜单的触发条件 ----
        document.addEventListener("click", function (e) {
            if (!menu.contains(e.target)) hideMenu();  // 点击菜单外
        });
        canvas.addEventListener("mousedown", function (e) {
            if (e.button === 0 || e.button === 1) hideMenu();  // 左键/中键
        });
        canvas.addEventListener("wheel", hideMenu);  // 滚轮

        // ---- 鼠标经纬度实时显示 ----
        var mouseCoordsEl = document.getElementById("mouseCoords");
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
                var lng = Cesium.Math.toDegrees(c.longitude);
                var lat = Cesium.Math.toDegrees(c.latitude);
                mouseCoordsEl.textContent =
                    "经度: " + lng.toFixed(6) + "°  纬度: " + lat.toFixed(6) + "°";
            }
        });

        // ============================================================
        //  标绘实体追踪（用于清空功能）
        // ============================================================
        var _drawingEntities = [];  // 所有绘制的 entity

        function trackEntity(e) { _drawingEntities.push(e); }
        function clearAllDrawings() {
            for (var i = 0; i < _drawingEntities.length; i++) {
                App.viewer.entities.remove(_drawingEntities[i]);
            }
            _drawingEntities = [];
        }
        var _measureLine   = null;   // 临时测距线 entity
        var _measureLabel  = null;   // 距离标签 entity
        var _measureStart  = null;   // 起点 {lng, lat, cartesian}
        var _measuring     = false;  // 是否处于测距模式

        function startMeasure(pick) {
            _measureStart = pick;
            _measuring = true;
            hideMenu();

            // 起点标记
            var sp = Cesium.Cartesian3.fromDegrees(pick.lng, pick.lat, 0);
            _measureLine = App.viewer.entities.add({
                polyline: {
                    positions: new Cesium.CallbackProperty(function () {
                        return [_measureStart.cartesian, _measureStart.cartesian];
                    }, false),
                    width: 2,
                    material: new Cesium.PolylineDashMaterialProperty({
                        color: Cesium.Color.YELLOW,
                        dashLength: 16
                    })
                }
            });
            _measureLabel = App.viewer.entities.add({
                position: sp,
                label: {
                    text: "0 m",
                    font: "16px bold Microsoft YaHei",
                    fillColor: Cesium.Color.YELLOW,
                    outlineColor: Cesium.Color.BLACK,
                    outlineWidth: 3,
                    style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                    verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                    pixelOffset: new Cesium.Cartesian2(0, -10)
                }
            });

            // 监听鼠标移动 + 左键点击
            canvas.style.cursor = "crosshair";
        }

        function onMeasureMouseMove(movement) {
            if (_measArea) return;  // 测面积模式不处理
            if (!_measuring || !_measureStart) return;
            var ray = App.viewer.camera.getPickRay(movement.endPosition);
            var cart = App.viewer.scene.globe.pick(ray, App.viewer.scene);
            if (!Cesium.defined(cart)) return;

            // 更新虚线
            _measureLine.polyline.positions = new Cesium.CallbackProperty(function () {
                return [_measureStart.cartesian, cart];
            }, false);

            // 计算距离
            var dist = Cesium.Cartesian3.distance(_measureStart.cartesian, cart);
            var txt = dist < 1000 ? dist.toFixed(1) + " m" : (dist / 1000).toFixed(2) + " km";

            // 更新标签位置（线段中点）
            var mid = Cesium.Cartesian3.lerp(_measureStart.cartesian, cart, 0.5, new Cesium.Cartesian3());
            _measureLabel.position = mid;
            _measureLabel.label.text = txt;
        }

        function onMeasureClick(click) {
            if (!_measuring) return;
            var ray = App.viewer.camera.getPickRay(click.position);
            var cart = App.viewer.scene.globe.pick(ray, App.viewer.scene);
            if (!Cesium.defined(cart)) return;

            _measuring = false;
            canvas.style.cursor = "default";

            // 移除临时实体
            App.viewer.entities.remove(_measureLine);
            App.viewer.entities.remove(_measureLabel);

            // 计算最终距离
            var dist = Cesium.Cartesian3.distance(_measureStart.cartesian, cart);
            var txt = dist < 1000 ? dist.toFixed(1) + " m" : (dist / 1000).toFixed(2) + " km";

            // 起点标记
            var sPos = Cesium.Cartesian3.fromDegrees(_measureStart.lng, _measureStart.lat, 0);
            var ePos = cart;
            var ec = Cesium.Cartographic.fromCartesian(cart);
            var eLng = Cesium.Math.toDegrees(ec.longitude);
            var eLat = Cesium.Math.toDegrees(ec.latitude);

            // 绘制固定黄线
            trackEntity(App.viewer.entities.add({
                polyline: {
                    positions: [sPos, ePos],
                    width: 3,
                    material: Cesium.Color.YELLOW
                }
            }));
            trackEntity(App.viewer.entities.add({
                position: mid,
                label: {
                    text: "距离: " + txt,
                    font: "16px bold Microsoft YaHei",
                    fillColor: Cesium.Color.YELLOW,
                    outlineColor: Cesium.Color.BLACK,
                    outlineWidth: 3,
                    style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                    verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                    pixelOffset: new Cesium.Cartesian2(0, -12)
                }
            }));

            // 清理
            _measureStart = null;
            _measureLine  = null;
            _measureLabel = null;
        }

        // ============================================================
        //  测面积功能：左键加点 → 实时面积 → 右键结束锁定
        // ============================================================
        var _areaPts    = [];       // [{lng, lat, cartesian}]
        var _areaPoly   = null;     // 临时 polygon entity
        var _areaLabel  = null;     // 面积标签 entity
        var _areaLines  = null;     // 临时边线 entity
        var _measArea   = false;    // 是否处于测面积模式

        function calcArea(points) {
            // 使用 Shoelace 公式（球面近似，取平均纬度缩放）
            if (points.length < 3) return 0;
            var sum = 0;
            for (var i = 0; i < points.length; i++) {
                var j = (i + 1) % points.length;
                sum += points[i].lng * points[j].lat;
                sum -= points[j].lng * points[i].lat;
            }
            var areaDeg = Math.abs(sum) / 2;
            // 1° lat ≈ 111320 m, 1° lng ≈ 111320 * cos(avgLat)
            var avgLat = 0;
            for (var k = 0; k < points.length; k++) avgLat += points[k].lat;
            avgLat /= points.length;
            var cosLat = Math.cos(Cesium.Math.toRadians(avgLat));
            return areaDeg * 111320 * 111320 * cosLat;  // m²
        }

        function startAreaMeasure(pick) {
            _areaPts = [pick];
            _measArea = true;
            hideMenu();
            canvas.style.cursor = "crosshair";

            // 临时面
            _areaPoly = App.viewer.entities.add({
                polygon: {
                    hierarchy: new Cesium.CallbackProperty(function () {
                        var pts = _areaPts.map(function (p) { return p.cartesian; });
                        if (pts.length < 3) pts.push(pts[0]); // 不够3点时不显示
                        return new Cesium.PolygonHierarchy(pts);
                    }, false),
                    material: Cesium.Color.YELLOW.withAlpha(0.25),
                    outline: false
                }
            });
            // 临时边线
            _areaLines = App.viewer.entities.add({
                polyline: {
                    positions: new Cesium.CallbackProperty(function () {
                        return _areaPts.map(function (p) { return p.cartesian; });
                    }, false),
                    width: 2,
                    material: new Cesium.PolylineDashMaterialProperty({
                        color: Cesium.Color.YELLOW,
                        dashLength: 16
                    })
                }
            });
            // 面积标签（几何中心）
            _areaLabel = App.viewer.entities.add({
                position: pick.cartesian,
                label: {
                    text: "0 m²",
                    font: "16px bold Microsoft YaHei",
                    fillColor: Cesium.Color.YELLOW,
                    outlineColor: Cesium.Color.BLACK,
                    outlineWidth: 3,
                    style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                    verticalOrigin: Cesium.VerticalOrigin.CENTER
                }
            });

            // 起点标记
            trackEntity(App.viewer.entities.add({
                position: Cesium.Cartesian3.fromDegrees(pick.lng, pick.lat, 0),
                point: { pixelSize: 8, color: Cesium.Color.YELLOW }
            }));
        }

        function onAreaClick(click) {
            if (!_measArea) return;
            var ray = App.viewer.camera.getPickRay(click.position);
            var cart = App.viewer.scene.globe.pick(ray, App.viewer.scene);
            if (!Cesium.defined(cart)) return;

            var c = Cesium.Cartographic.fromCartesian(cart);
            var lng = Cesium.Math.toDegrees(c.longitude);
            var lat = Cesium.Math.toDegrees(c.latitude);

            _areaPts.push({ lng: lng, lat: lat, cartesian: cart });

            // 顶点标记
            trackEntity(App.viewer.entities.add({
                position: Cesium.Cartesian3.fromDegrees(lng, lat, 0),
                point: { pixelSize: 8, color: Cesium.Color.YELLOW }
            }));

            // 更新面积标签
            var area = calcArea(_areaPts);
            var txt = area < 1e6 ? Math.round(area).toLocaleString() + " m²"
                               : (area / 1e6).toFixed(3) + " km²";
            _areaLabel.label.text = txt;
        }

        function onAreaRightClick() {
            if (!_measArea || _areaPts.length < 3) return;
            _measArea = false;
            canvas.style.cursor = "default";

            // 移除临时实体
            App.viewer.entities.remove(_areaPoly);
            App.viewer.entities.remove(_areaLines);
            App.viewer.entities.remove(_areaLabel);

            // 最终面积
            var area = calcArea(_areaPts);
            var txt = area < 1e6 ? Math.round(area).toLocaleString() + " m²"
                               : (area / 1e6).toFixed(3) + " km²";

            // 锁定多边形
            var h = _areaPts.map(function (p) { return p.cartesian; });
            trackEntity(App.viewer.entities.add({
                polygon: {
                    hierarchy: new Cesium.PolygonHierarchy(h),
                    material: Cesium.Color.YELLOW.withAlpha(0.15),
                    outline: true,
                    outlineColor: Cesium.Color.YELLOW,
                    outlineWidth: 2
                }
            }));
            // 面积标签
            var sum = new Cesium.Cartesian3();
            for (var i = 0; i < h.length; i++) Cesium.Cartesian3.add(sum, h[i], sum);
            var center = Cesium.Cartesian3.divideByScalar(sum, h.length, new Cesium.Cartesian3());
            trackEntity(App.viewer.entities.add({
                position: center,
                label: {
                    text: "面积: " + txt,
                    font: "16px bold Microsoft YaHei",
                    fillColor: Cesium.Color.YELLOW,
                    outlineColor: Cesium.Color.BLACK,
                    outlineWidth: 3,
                    style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                    verticalOrigin: Cesium.VerticalOrigin.CENTER
                }
            }));

            _areaPts   = [];
            _areaPoly  = null;
            _areaLines = null;
            _areaLabel = null;
        }

        // 统一左键/右键处理，根据模式分发
        function onLeftClick(click) {
            if (_measuring) onMeasureClick(click);
            else if (_measArea) onAreaClick(click);
        }
        function onRightClick() {
            if (_measArea) { onAreaRightClick(); return; }
        }

        var handler = new Cesium.ScreenSpaceEventHandler(canvas);
        handler.setInputAction(onMeasureMouseMove, Cesium.ScreenSpaceEventType.MOUSE_MOVE);
        handler.setInputAction(onLeftClick, Cesium.ScreenSpaceEventType.LEFT_CLICK);
        handler.setInputAction(onRightClick, Cesium.ScreenSpaceEventType.RIGHT_CLICK);
    }

})();
