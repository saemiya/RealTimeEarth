/* ========================================
   mapConfig.js — Cesium 地图初始化（参照掘金离线部署方案）

   职责：
     1. 离线：禁用 Ion，使用本地 Bing 卫星瓦片
     2. 在线：使用高德卫星影像
     3. 创建 Cesium.Viewer 并挂载到 App.viewer

   依赖：Cesium.js（index.html 中已设置 CESIUM_BASE_URL + 禁用 Ion）
   产出：App.viewer

   关键设计（参照 https://juejin.cn/post/7496491075513417728）：
     - imageryProvider: false  阻止 Cesium 加载默认 Ion 底图
     - Viewer 创建后通过 addImageryProvider() 添加本地瓦片
     - skyBox/skyAtmosphere: false  关闭 Cesium 默认星空/大气，再加载本地星云星空盒
   ======================================== */

var App = window.App || {};

(function () {

    // ================================================================
    //  部署模式配置
    // ================================================================
    App.OFFLINE_MODE = false;   // true=离线  false=在线
    App.DEFAULT_CAMERA_HEIGHT = 18000000.0; // 完整地球视角，留出星云背景空间

    // 离线：本地 Bing 卫星瓦片（tiles/satellite/{z}/{x}/{y}.jpg，1~12 级）
    var LOCAL_TILE_URL = "/tiles/satellite/{z}/{x}/{y}.jpg";
    var COSMIC_SKYBOX_URL = "/pic/cosmic-skybox-selected-2k.png";

    // 在线：高德地图 Key
    App.AMAP_KEY = "f240e4a399ded40295118aa6db3d78fd";

    // ----------------------------------------------------------
    // Cesium Ion — 仅在线模式设置 token（离线已在 index.html 中设为 undefined）
    // ----------------------------------------------------------
    if (!App.OFFLINE_MODE) {
        Cesium.Ion.defaultAccessToken =
            "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJqdGkiOiJkNDQyYzE2NC1mMGJmLTQ4YzEtODVmYS00NmViZTg3ZWM4OGUiLCJpZCI6NDM5Nzk4LCJzdWIiOiJFbWl5YSIsImlzcyI6Imh0dHBzOi8vYXBpLmNlc2l1bS5jb20iLCJhdWQiOiJUZXN0RWFydGgiLCJpYXQiOjE3ODA0NzY0MDh9.8ToeIbDdXmH6_JL0QTNKwzK7j6-DjVcI2mIO2HwU5-0";
    }

    // ----------------------------------------------------------
    // 根据部署模式创建影像提供器（不包 ImageryLayer，直接传 provider）
    // ----------------------------------------------------------
    function createImageryProvider() {
        if (App.OFFLINE_MODE) {
            // ---- 离线：本地 Bing 卫星瓦片 ----
            if (LOCAL_TILE_URL) {
                console.log("[mapConfig] 离线模式 — 本地瓦片: " + LOCAL_TILE_URL);
                return new Cesium.UrlTemplateImageryProvider({
                    url: LOCAL_TILE_URL,
                    minimumLevel: 1,
                    maximumLevel: 18,  // 超出的级别自动用低分辨率瓦片拉伸
                });
            } else {
                console.log("[mapConfig] 离线模式 — 内置网格图（无本地瓦片）");
                return new Cesium.TileCoordinatesImageryProvider();
            }
        } else {
            // ---- 在线：高德卫星影像 + ArcGIS 兜底 ----
            console.log("[mapConfig] 在线模式 — 高德卫星影像");
            return new Cesium.UrlTemplateImageryProvider({
                url: "https://webst0{s}.is.autonavi.com/appmaptile?style=6&x={x}&y={y}&z={z}",
                subdomains: ["1", "2", "3", "4"],
                maximumLevel: 18,
            });
        }
    }

    // ----------------------------------------------------------
    // 创建 Cesium.Viewer
    //   - geocoder / baseLayerPicker 始终 true，离线时用 CSS 隐藏 geocoder
    //   - imageryProvider: false → 阻止默认 Ion 底图
    // ----------------------------------------------------------
    App.viewer = new Cesium.Viewer("cesiumContainer", {
        imageryProvider: false,
        terrainProvider: new Cesium.EllipsoidTerrainProvider(),
        animation: false,
        baseLayerPicker: true,
        fullscreenButton: false,
        geocoder: false,
        homeButton: false,
        infoBox: false,
        sceneModePicker: true,
        selectionIndicator: false,
        timeline: false,
        navigationHelpButton: false,
        skyBox: false,
        skyAtmosphere: false,
        shouldAnimate: true,
        // ★ 内存优化：限制帧率 + 按需渲染
        targetFrameRate: 60,
        requestRenderMode: true,
        maximumRenderTimeChange: 0.5,
        // ★ 限制 GPU 瓦片缓存（默认 1000，降低到 200）
        imageryProvider: false,  // 在下方手动添加
        contextOptions: {
            webgl: {
                alpha: true,
                failIfMajorPerformanceCaveat: false,
                // ★ 限制 WebGL 资源
                maximumRenderbufferSize: 4096,
            },
        },
    });

    // 星空盒由 Cesium 绘制在地球后方；六面共用方形星场纹理，保持离线可用。
    App.viewer.scene.skyBox = new Cesium.SkyBox({
        sources: {
            positiveX: COSMIC_SKYBOX_URL,
            negativeX: COSMIC_SKYBOX_URL,
            positiveY: COSMIC_SKYBOX_URL,
            negativeY: COSMIC_SKYBOX_URL,
            positiveZ: COSMIC_SKYBOX_URL,
            negativeZ: COSMIC_SKYBOX_URL,
        },
    });
    App.viewer.scene.backgroundColor = Cesium.Color.fromCssColorString("#050b18");

    // 参考态势地图的深海蓝底色，只调整影像层，不压暗卫星点位和标绘。
    function styleMissionImagery(layer) {
        if (!layer) return;
        // 地名和境界是透明注记，不能套用卫星底图的压暗滤镜。
        if (layer.imageryProvider && layer.imageryProvider._gisReferenceOverlay) return;
        layer.brightness = 0.35;
        layer.contrast = 1.08;
        layer.saturation = 0.48;
        layer.gamma = 0.9;
        // 近黑像素透出地球底色；CSS 叠色层再统一海面的蓝黑色。
        layer.colorToAlpha = Cesium.Color.BLACK;
        layer.colorToAlphaThreshold = 0.08;
    }
    App.viewer.scene.imageryLayers.layerAdded.addEventListener(styleMissionImagery);

    // ★ 限制 Cesium 内部瓦片缓存大小（减少 GPU 内存占用）
    if (App.viewer.scene.globe) {
        App.viewer.scene.globe.maximumScreenSpaceError = 3;
        App.viewer.scene.globe.tileCacheSize = 200;
    }


    // 隐藏 Cesium 默认版权信息
    App.viewer.cesiumWidget.creditContainer.style.display = "none";

    // ── 全局 Cesium 渲染错误处理：捕获 Worker 中的 ArrayBuffer 溢出等致命错误 ──
    App.viewer.scene.renderError.addEventListener(function (scene, error) {
        console.error("[Cesium] 渲染错误:", error);
        // 防止渲染循环彻底停止：尝试继续渲染下一帧
        setTimeout(function () {
            if (App.viewer && !App.viewer.isDestroyed()) {
                App.viewer.scene.requestRender();
            }
        }, 100);
    });

    // 鼠标控制：
    //   左键拖拽 → 旋转地球
    //   中键拖拽 → 相机倾斜
    //   右键拖拽 → 相机拉高/拉低
    var sc = App.viewer.scene.screenSpaceCameraController;
    sc.rotateEventTypes = [Cesium.CameraEventType.LEFT_DRAG];
    sc.tiltEventTypes   = [Cesium.CameraEventType.MIDDLE_DRAG];
    sc.zoomEventTypes   = [
        Cesium.CameraEventType.RIGHT_DRAG
    ];
    sc.enableTilt = true;
    // 拖动/缩放手感优化：左键旋转保留轻微惯性，滚轮交给下方自定义动画处理。
    sc.inertiaSpin = 0.86;
    sc.inertiaTranslate = 0.82;
    sc.inertiaZoom = 0.88;
    sc.maximumMovementRatio = 0.045;
    sc.minimumZoomDistance = 80.0;
    sc.maximumZoomDistance = 90000000.0;

    // 阻止浏览器拦截中键事件（autoscroll）
    var canvas = App.viewer.scene.canvas;
    // 在线状态和搜索控件放到 OMM 上传左侧；地图模式与底图控件放在右侧工具栏。
    App._placeHeaderControl = function (el) {
        var anchor = document.getElementById("ommFileInput");
        if (!el || !anchor || !anchor.parentNode) return false;
        el.classList.add("header-map-control");
        anchor.parentNode.insertBefore(el, anchor);
        return true;
    };

    function placeCesiumToolbarControls() {
        var toggleBtn = document.getElementById("btnToggleMode");
        App._placeHeaderControl(toggleBtn);
        App._placeHeaderControl(App._customGeocoderContainer);
        var sceneModeControl = document.querySelector(".cesium-sceneModePicker-wrapper");
        var sceneModeSlot = document.getElementById("sceneModeControlSlot");
        if (sceneModeControl && sceneModeSlot && sceneModeControl.parentNode !== sceneModeSlot) {
            sceneModeControl.classList.remove("header-map-control");
            sceneModeSlot.appendChild(sceneModeControl);
        }

        // Cesium 1.60 的底图按钮与弹层是同级节点，必须一起移动才能保持原生切换功能。
        var baseLayerMenu = document.querySelector(".cesium-baseLayerPicker-dropDown");
        var baseLayerButton = baseLayerMenu && baseLayerMenu.previousElementSibling;
        var baseLayerSlot = document.getElementById("baseLayerControlSlot");
        if (baseLayerSlot && baseLayerButton && baseLayerButton.tagName === "BUTTON") {
            if (baseLayerButton.parentNode !== baseLayerSlot) baseLayerSlot.appendChild(baseLayerButton);
            if (baseLayerMenu.parentNode !== baseLayerSlot) baseLayerSlot.appendChild(baseLayerMenu);
            baseLayerButton.setAttribute("aria-label", "切换底图");
        }
    }

    // 滚轮平滑缩放：把单次 wheel 输入分摊到多帧，让视角变化有轻微动画感。
    (function installSmoothWheelZoom() {
        var camera = App.viewer.camera;
        var scene = App.viewer.scene;
        var zoomCueLayer = document.getElementById("cesiumContainer");
        var remaining = 0;
        var animating = false;
        var lastZoomCueTime = 0;

        function clamp(value, min, max) {
            return Math.max(min, Math.min(max, value));
        }

        function getCameraHeight() {
            return Cesium.Cartographic.fromCartesian(camera.positionWC).height;
        }

        // 方框只提供滚轮方向反馈，不接收鼠标事件，也不改变 Cesium 的相机计算。
        function showWheelZoomCue(e) {
            var now = performance.now();
            if (!zoomCueLayer || now - lastZoomCueTime < 60) return;
            lastZoomCueTime = now;

            var rect = zoomCueLayer.getBoundingClientRect();
            var cue = document.createElement("span");
            cue.className = "map-wheel-zoom-cue " + (e.deltaY < 0 ? "is-zoom-in" : "is-zoom-out");
            cue.setAttribute("aria-hidden", "true");
            cue.style.left = (e.clientX - rect.left) + "px";
            cue.style.top = (e.clientY - rect.top) + "px";
            zoomCueLayer.appendChild(cue);
            cue.addEventListener("animationend", function () { cue.remove(); }, { once: true });
        }

        function animateZoom() {
            if (Math.abs(remaining) < 0.5) {
                remaining = 0;
                animating = false;
                return;
            }
            var height = getCameraHeight();
            var step = remaining * 0.22;
            remaining -= step;

            if (step < 0 && height > sc.minimumZoomDistance) {
                camera.zoomIn(Math.min(Math.abs(step), height - sc.minimumZoomDistance));
            } else if (step > 0 && height < sc.maximumZoomDistance) {
                camera.zoomOut(Math.min(step, sc.maximumZoomDistance - height));
            }

            if (scene.requestRender) scene.requestRender();
            requestAnimationFrame(animateZoom);
        }

        canvas.addEventListener("wheel", function (e) {
            e.preventDefault();
            if (e.deltaY === 0) return;
            showWheelZoomCue(e);
            var height = getCameraHeight();
            var wheelSteps = clamp(Math.abs(e.deltaY) / 120, 0.35, 2.5);
            var distance = clamp(height * 0.085 * wheelSteps, 25, 1800000);
            remaining += (e.deltaY > 0 ? distance : -distance);
            remaining = clamp(remaining, -height * 0.8, height * 1.2);
            if (!animating) {
                animating = true;
                requestAnimationFrame(animateZoom);
            }
        }, { passive: false });
    })();
    canvas.addEventListener("mousedown", function (e) {
        if (e.button === 1) { e.preventDefault(); e.stopPropagation(); }
    });
    canvas.addEventListener("mouseup", function (e) {
        if (e.button === 1) { e.preventDefault(); e.stopPropagation(); }
    });
    canvas.addEventListener("contextmenu", function (e) {
        e.preventDefault(); // 阻止右键菜单
    });

    // ── 自定义高德地理编码搜索 ──
    (function setupCustomGeocoder() {
        var container = document.createElement("div");
        container.style.cssText =
            "display:inline-block;vertical-align:middle;position:relative;margin:0 2px;";

        var input = document.createElement("input");
        input.type = "text";
        input.placeholder = "搜索地名 或 经度,纬度";
        input.style.cssText =
            "width:220px;height:32px;padding:0 10px;border:1px solid #444;border-radius:0;" +
            "background:#303336;color:#edffff;font-size:15px;font-family:'Microsoft YaHei',sans-serif;" +
            "outline:none;box-sizing:border-box;vertical-align:middle;";
        input.addEventListener("focus", function () { input.style.borderColor = "#aef"; });
        input.addEventListener("blur",  function () { input.style.borderColor = "#444"; });

        var list = document.createElement("ul");
        list.style.cssText =
            "display:none;position:absolute;top:34px;left:0;width:220px;max-height:200px;" +
            "overflow-y:auto;background:#303336;border:1px solid #444;list-style:none;" +
            "margin:0;padding:0;font-size:14px;color:#edffff;z-index:1000;";

        container.appendChild(input);
        container.appendChild(list);
        App._customGeocoderContainer = container;

        function insertToHeaderControls() {
            return App._placeHeaderControl && App._placeHeaderControl(container);
        }
        if (!insertToHeaderControls()) { setTimeout(insertToHeaderControls, 1000); }

        // ── 飞行到指定坐标 ──
        function flyTo(lng, lat) {
            App.viewer.camera.flyTo({
                destination: Cesium.Cartesian3.fromDegrees(lng, lat, 50000),
                duration: 1.5,
            });
        }

        // ── 尝试解析坐标字符串 "lng,lat" 或 "lat,lng" ──
        function tryParseCoord(str) {
            var parts = str.split(/[,\s]+/);
            if (parts.length !== 2) return null;
            var a = parseFloat(parts[0]), b = parseFloat(parts[1]);
            if (isNaN(a) || isNaN(b)) return null;
            // 判断经纬度顺序：第一个值在 [-180,180] 为经度
            if (Math.abs(a) <= 180 && Math.abs(b) <= 90) return { lng: a, lat: b };
            if (Math.abs(b) <= 180 && Math.abs(a) <= 90) return { lng: b, lat: a };
            return { lng: a, lat: b }; // 信任用户输入顺序
        }

        // ── 内置常用中文地名库（兜底）──
        var BUILTIN_PLACES = {
            "中国":    [104.0, 35.0, 5000000],
            "北京":    [116.40, 39.90, 50000],
            "上海":    [121.47, 31.23, 50000],
            "广州":    [113.26, 23.13, 50000],
            "深圳":    [114.06, 22.54, 50000],
            "成都":    [104.07, 30.57, 50000],
            "重庆":    [106.55, 29.57, 50000],
            "武汉":    [114.30, 30.60, 50000],
            "西安":    [108.94, 34.26, 50000],
            "杭州":    [120.15, 30.28, 50000],
            "南京":    [118.79, 32.06, 50000],
            "天津":    [117.19, 39.13, 50000],
            "长沙":    [112.97, 28.23, 50000],
            "青岛":    [120.38, 36.07, 50000],
            "大连":    [121.61, 38.91, 50000],
            "厦门":    [118.08, 24.48, 50000],
            "哈尔滨":  [126.53, 45.80, 50000],
            "沈阳":    [123.43, 41.80, 50000],
            "郑州":    [113.65, 34.76, 50000],
            "济南":    [117.00, 36.67, 50000],
            "昆明":    [102.71, 25.04, 50000],
            "拉萨":    [91.11,  29.65, 50000],
            "台北":    [121.56, 25.03, 50000],
            "香港":    [114.17, 22.28, 50000],
            "东京":    [139.69, 35.69, 50000],
            "纽约":    [-74.01, 40.71, 50000],
            "伦敦":    [-0.13,  51.51, 50000],
            "巴黎":    [2.35,   48.86, 50000],
        };

        function matchBuiltin(query) {
            var q = query.trim();
            // 精确匹配
            if (BUILTIN_PLACES[q]) return [{ name: q, lon: BUILTIN_PLACES[q][0], lat: BUILTIN_PLACES[q][1] }];
            // 模糊匹配
            var matches = [];
            for (var k in BUILTIN_PLACES) {
                if (k.indexOf(q) >= 0 || q.indexOf(k) >= 0) {
                    matches.push({ name: k, lon: BUILTIN_PLACES[k][0], lat: BUILTIN_PLACES[k][1] });
                }
            }
            return matches;
        }

        // ── Nominatim 搜索（OSM）──
        function searchPlace(query, callback) {
            // 先查内置库
            var builtin = matchBuiltin(query);
            if (builtin.length > 0) { callback(builtin); return; }

            var url = "https://nominatim.openstreetmap.org/search" +
                      "?q=" + encodeURIComponent(query) +
                      "&format=json&limit=5&accept-language=zh";
            var xhr = new XMLHttpRequest();
            xhr.open("GET", url);
            xhr.setRequestHeader("User-Agent", "RealTimeGISMap/1.0");
            xhr.timeout = 5000;
            xhr.onload = function () {
                if (xhr.status === 200) {
                    try {
                        var arr = JSON.parse(xhr.responseText);
                        callback(arr.map(function (r) {
                            return { name: r.display_name, lon: r.lon, lat: r.lat };
                        }));
                    } catch (e) { console.warn("[Geo] parse error", e); callback([]); }
                } else { console.warn("[Geo] HTTP " + xhr.status); callback([]); }
            };
            xhr.onerror = function () { console.warn("[Geo] XHR error"); callback([]); };
            xhr.ontimeout = function () { console.warn("[Geo] timeout"); callback([]); };
            xhr.send();
        }

        // 输入搜索（Nominatim）
        var searchTimer = null;
        input.addEventListener("input", function () {
            clearTimeout(searchTimer);
            var val = input.value.trim();
            if (val.length < 2) { list.style.display = "none"; return; }
            searchTimer = setTimeout(function () {
                searchPlace(val, function (results) {
                    list.innerHTML = "";
                    if (!results || results.length === 0) { list.style.display = "none"; return; }
                    for (var i = 0; i < results.length; i++) {
                        var r = results[i];
                        var li = document.createElement("li");
                        li.textContent = r.name || r.display_name || "";
                        li.style.cssText =
                            "padding:6px 10px;cursor:pointer;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;";
                        (function (loc) {
                            li.addEventListener("mousedown", function () {
                                input.value = loc.name || loc.display_name || "";
                                list.style.display = "none";
                                flyTo(parseFloat(loc.lon), parseFloat(loc.lat));
                            });
                        })(r);
                        list.appendChild(li);
                    }
                    list.style.display = "block";
                });
            }, 300);
        });

        // 点击外部关闭
        document.addEventListener("click", function (e) {
            if (!container.contains(e.target)) list.style.display = "none";
        });

        // 回车：坐标解析 或 Nominatim 搜索
        input.addEventListener("keydown", function (e) {
            if (e.key !== "Enter") return;
            clearTimeout(searchTimer);
            list.style.display = "none";
            var val = input.value.trim();
            if (!val) return;

            var coord = tryParseCoord(val);
            if (coord) { flyTo(coord.lng, coord.lat); return; }

            searchPlace(val, function (results) {
                if (results.length > 0) {
                    flyTo(parseFloat(results[0].lon), parseFloat(results[0].lat));
                    input.value = results[0].name || results[0].display_name || val;
                } else {
                    App.showToast && App.showToast("未找到: " + val, "warn");
                }
            });
        });

        if (App.OFFLINE_MODE) container.style.display = "none";
    })();

    // ★ 初始底图：延迟加载确保 Cesium 场景完全初始化
    setTimeout(function () {
        var layers = App.viewer.scene.imageryLayers;
        while (layers.length > 0) layers.remove(layers.get(0));
        var provider = createImageryProvider();
        styleMissionImagery(layers.addImageryProvider(provider));
        App.viewer.scene.requestRender();
    }, 500);

    // ★ 地球底色设为深色，放大无瓦片时不突兀
    if (App.viewer.scene.globe) {
        App.viewer.scene.globe.baseColor = Cesium.Color.fromCssColorString("#07121b");
    }

    // ★ 将 Cesium 模式与底图控件安放到右侧工具栏
    placeCesiumToolbarControls();
    setTimeout(placeCesiumToolbarControls, 500);
    setTimeout(placeCesiumToolbarControls, 1200);

    // ★ 比例尺 + 相机高度实时更新
    function formatDistance(meters) {
        if (meters >= 1e6)  return (meters / 1e3).toFixed(0) + " km";
        if (meters >= 1e3)  return (meters / 1e3).toFixed(1) + " km";
        if (meters >= 1)    return meters.toFixed(0) + " m";
        return (meters * 100).toFixed(0) + " cm";
    }

    function updateInfoBar() {
        var scene = App.viewer.scene;
        var camera = App.viewer.camera;

        // 相机高度
        var height = camera.positionCartographic.height;
        var heightEl = document.getElementById("cameraHeight");
        if (heightEl) {
            heightEl.textContent = "高度: " + formatDistance(height);
        }

        // 比例尺
        var ratioEl = document.getElementById("scaleRatio");
        var canvas = document.getElementById("scaleCanvas");
        var labelEl = document.getElementById("scaleLabel");
        if (ratioEl && canvas && labelEl) {
            try {
                var cv = scene.canvas;
                var center = new Cesium.Cartesian2(cv.width / 2, cv.height / 2);
                var ellipsoid = scene.globe.ellipsoid;
                var cartesian = scene.camera.pickEllipsoid(center, ellipsoid);
                if (Cesium.defined(cartesian)) {
                    var right = new Cesium.Cartesian2(center.x + 100, center.y);
                    var rightCartesian = scene.camera.pickEllipsoid(right, ellipsoid);
                    if (Cesium.defined(rightCartesian)) {
                        var dist100px = Cesium.Cartesian3.distance(cartesian, rightCartesian);
                        var barWidth = canvas.width; // 100px canvas
                        var totalDist = dist100px * (barWidth / 100);

                        // 1:xxx 比例
                        var ratio = Math.round(dist100px / (100 * 0.0002645833));
                        ratioEl.textContent = "比例尺: 1:" + ratio.toLocaleString();

                        // 绘制比例尺线段
                        var ctx = canvas.getContext("2d");
                        var w = canvas.width, h = canvas.height;
                        ctx.clearRect(0, 0, w, h);

                        var midY = h / 2;
                        var tickH = h * 0.7;

                        // 水平线段
                        ctx.strokeStyle = "#fff";
                        ctx.lineWidth = 2;
                        ctx.beginPath();
                        ctx.moveTo(2, midY);
                        ctx.lineTo(w - 2, midY);
                        ctx.stroke();

                        // 左端竖线
                        ctx.lineWidth = 1.5;
                        ctx.beginPath();
                        ctx.moveTo(2, midY - tickH / 2);
                        ctx.lineTo(2, midY + tickH / 2);
                        ctx.stroke();

                        // 右端竖线
                        ctx.beginPath();
                        ctx.moveTo(w - 2, midY - tickH / 2);
                        ctx.lineTo(w - 2, midY + tickH / 2);
                        ctx.stroke();

                        // 右侧标签
                        labelEl.textContent = formatDistance(totalDist);
                    }
                }
            } catch (e) { /* ignore */ }
        }
    }

    // 每帧更新
    App.viewer.scene.postRender.addEventListener(updateInfoBar);

    // ----------------------------------------------------------
    // 离线/在线 UI 初始化
    // ----------------------------------------------------------
    function applyModeUI() {
        // 自定义 geocoder 显隐（inline-block 匹配 Cesium 工具栏）
        if (App._customGeocoderContainer) {
            App._customGeocoderContainer.style.display = App.OFFLINE_MODE ? "none" : "inline-block";
        }
        if (App.OFFLINE_MODE) {
            updateBaseLayerPicker(false);
        } else {
            updateBaseLayerPicker(true);
        }
    }

    /**
     * 更新底图切换器选项
     * @param {boolean} isOnline — true=在线（Cesium 默认选项） false=离线（本地瓦片）
     */
    function updateBaseLayerPicker(isOnline) {
        try {
            var vm = App.viewer.baseLayerPicker.viewModel;
            // 清空现有影像选项
            vm.imageryProviderViewModels.splice(0, vm.imageryProviderViewModels.length);
            // 清空地形选项（移除 Cesium World Terrain，仅保留默认椭球体）
            vm.terrainProviderViewModels.splice(0, vm.terrainProviderViewModels.length);

            if (isOnline) {
                // 在线：高德卫星图
                vm.imageryProviderViewModels.push(new Cesium.ProviderViewModel({
                    name: "高德卫星图",
                    tooltip: "高德在线卫星影像",
                    iconUrl: Cesium.buildModuleUrl("Widgets/Images/ImageryProviders/esriWorldImagery.png"),
                    creationFunction: function () {
                        return new Cesium.UrlTemplateImageryProvider({
                            url: "https://webst0{s}.is.autonavi.com/appmaptile?style=6&x={x}&y={y}&z={z}",
                            subdomains: ["1", "2", "3", "4"],
                            maximumLevel: 18,
                        });
                    },
                }));
                // 在线：高德道路图
                vm.imageryProviderViewModels.push(new Cesium.ProviderViewModel({
                    name: "高德道路图",
                    tooltip: "高德在线道路地图",
                    iconUrl: Cesium.buildModuleUrl("Widgets/Images/ImageryProviders/openStreetMap.png"),
                    creationFunction: function () {
                        return new Cesium.UrlTemplateImageryProvider({
                            url: "https://webrd0{s}.is.autonavi.com/appmaptile?lang=zh_cn&size=1&scale=1&style=8&x={x}&y={y}&z={z}",
                            subdomains: ["1", "2", "3", "4"],
                            maximumLevel: 18,
                        });
                    },
                }));
            } else {
                // 离线：本地 Bing 卫星瓦片
                if (LOCAL_TILE_URL) {
                    vm.imageryProviderViewModels.push(new Cesium.ProviderViewModel({
                        name: "本地卫星图",
                        tooltip: "离线 Bing 卫星影像（1~12 级）",
                        iconUrl: Cesium.buildModuleUrl("Widgets/Images/ImageryProviders/esriWorldImagery.png"),
                        creationFunction: function () {
                            return new Cesium.UrlTemplateImageryProvider({
                                url: LOCAL_TILE_URL,
                                minimumLevel: 1,
                                maximumLevel: 12,
                            });
                        },
                    }));
                }
                // 离线：内置网格图（fallback）
                vm.imageryProviderViewModels.push(new Cesium.ProviderViewModel({
                    name: "网格图",
                    tooltip: "Cesium 内置瓦片坐标网格（完全离线）",
                    iconUrl: Cesium.buildModuleUrl("Widgets/Images/ImageryProviders/naturalEarthII.png"),
                    creationFunction: function () {
                        return new Cesium.TileCoordinatesImageryProvider();
                    },
                }));
            }
        } catch (e) {
            console.warn("[mapConfig] 更新底图切换器失败: " + e.message);
        }
    }

    // 初始应用离线 UI
    applyModeUI();

    // ================================================================
    //  在线/离线切换
    //   由右上角 #btnToggleMode 按钮 onclick 调用
    // ================================================================
    App.toggleMapMode = function () {
        App.OFFLINE_MODE = !App.OFFLINE_MODE;

        // 切换 Ion 令牌
        if (App.OFFLINE_MODE) {
            Cesium.Ion.defaultAccessToken = undefined;
            Cesium.Ion.defaultServer = new Cesium.Resource({ url: "http://ion-disabled.localhost/" });
        } else {
            Cesium.Ion.defaultAccessToken =
                "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJqdGkiOiJkNDQyYzE2NC1mMGJmLTQ4YzEtODVmYS00NmViZTg3ZWM4OGUiLCJpZCI6NDM5Nzk4LCJzdWIiOiJFbWl5YSIsImlzcyI6Imh0dHBzOi8vYXBpLmNlc2l1bS5jb20iLCJhdWQiOiJUZXN0RWFydGgiLCJpYXQiOjE3ODA0NzY0MDh9.8ToeIbDdXmH6_JL0QTNKwzK7j6-DjVcI2mIO2HwU5-0";
        }

        // 移除所有现有影像图层
        var layers = App.viewer.scene.imageryLayers;
        while (layers.length > 0) {
            layers.remove(layers.get(0));
        }

        // 添加新模式底图
        var provider = createImageryProvider();
        var newLayer = new Cesium.ImageryLayer(provider);
        layers.add(newLayer);
        styleMissionImagery(newLayer);

        // ★ 更新 UI：geocoder 显隐 + baseLayerPicker 选项
        applyModeUI();

        // 更新按钮图标和样式
        var btn = document.getElementById("btnToggleMode");
        if (btn) {
            var icon = btn.querySelector(".toggle-icon");
            var label = btn.querySelector(".toggle-label");
            if (App.OFFLINE_MODE) {
                icon.textContent = "📡";
                label.textContent = "离线";
                btn.title = "当前：离线本地瓦片 — 点击切换在线高德卫星图";
                btn.className = "offline";
            } else {
                icon.textContent = "🌐";
                label.textContent = "在线";
                btn.title = "当前：在线高德卫星图 — 点击切换离线本地瓦片";
                btn.className = "online";
            }
        }

        console.log("[mapConfig] 已切换至 " + (App.OFFLINE_MODE ? "离线（本地瓦片）" : "在线（高德卫星）") + " 模式");
    };

    // 初始化按钮状态（匹配默认离线模式）
    (function initToggleBtn() {
        var btn = document.getElementById("btnToggleMode");
        if (btn && App.OFFLINE_MODE) {
            btn.className = "offline";
        }
    })();

    // ----------------------------------------------------------
    // 初始相机视角 — 展示完整地球与周围星云，仍以大西洋西部为中心。
    // ----------------------------------------------------------
    App.viewer.camera.flyTo({
        destination: Cesium.Cartesian3.fromDegrees(-74.0, 24.0, App.DEFAULT_CAMERA_HEIGHT),
        orientation: {
            heading: Cesium.Math.toRadians(0.0),
            pitch: Cesium.Math.toRadians(-90.0),
            roll: 0.0,
        },
        duration: 3.0,
    });

    // ================================================================
    //  地球自动旋转（鼠标空闲时）
    // ================================================================
    (function setupAutoRotation() {
        var IDLE_TIMEOUT = 3000;          // 3 秒无操作后开始旋转
        var ROTATE_SPEED = 0.03;          // 度/帧（约 1.8°/s @60fps）
        var WIDE_VIEW_HEIGHT = 2000000;   // 大视角阈值：相机高度 > 2000km 才自动旋转
        var _idleTimer = null;
        var _shouldRotate = false;
        var _selfRotating = false;        // 防止 camera.rotate 触发 moveStart 反馈
        var _rotationEnabled = true;
        var _morphing = false;
        var scene = App.viewer.scene;

        function updateRotationControl() {
            var button = document.getElementById("btnGlobeRotation");
            if (!button) return;
            var in3D = !_morphing && scene.mode === Cesium.SceneMode.SCENE3D;
            var enabled = in3D && _rotationEnabled;
            button.disabled = !in3D;
            button.classList.toggle("active", enabled);
            button.setAttribute("aria-pressed", String(enabled));
            button.textContent = enabled ? "⟳" : "⏸";
            var label = !in3D ? "2D 模式下地球不旋转" : enabled ? "关闭地球旋转" : "开启地球旋转";
            button.title = label;
            button.setAttribute("aria-label", label);
        }

        // ★ 只注册一次 preRender，通过标志位控制是否旋转（避免 add/removeEventListener 坑）
        App.viewer.scene.preRender.addEventListener(function () {
            if (_shouldRotate && _rotationEnabled && scene.mode === Cesium.SceneMode.SCENE3D) {
                App.viewer.scene.camera.rotate(
                    Cesium.Cartesian3.UNIT_Z,
                    Cesium.Math.toRadians(-ROTATE_SPEED)
                );
            }
        });

        function startRotation() {
            if (!_rotationEnabled || _morphing || scene.mode !== Cesium.SceneMode.SCENE3D) return;
            _shouldRotate = true;
            _selfRotating = true;
            scene.requestRender();
        }

        function stopRotation() {
            _shouldRotate = false;
            _selfRotating = false;
        }

        function cancelPendingRotation() {
            stopRotation();
            if (_idleTimer) {
                clearTimeout(_idleTimer);
                _idleTimer = null;
            }
        }

        function resetIdleTimer() {
            cancelPendingRotation();
            if (!_rotationEnabled || _morphing || scene.mode !== Cesium.SceneMode.SCENE3D) return;
            _idleTimer = setTimeout(function () {
                var height = App.viewer.camera.positionCartographic.height;
                if (height > WIDE_VIEW_HEIGHT) {
                    startRotation();
                }
            }, IDLE_TIMEOUT);
        }

        function restartRotationAfterReset() {
            cancelPendingRotation();
            if (!_rotationEnabled || _morphing || scene.mode !== Cesium.SceneMode.SCENE3D) return;
            _idleTimer = setTimeout(startRotation, IDLE_TIMEOUT);
        }

        // Cesium 切换维度时立即停止旋转；返回 3D 后恢复默认开启状态。
        scene.morphStart.addEventListener(function () {
            _morphing = true;
            cancelPendingRotation();
            updateRotationControl();
        });
        scene.morphComplete.addEventListener(function (transitioner, oldMode, newMode) {
            _morphing = false;
            _rotationEnabled = newMode === Cesium.SceneMode.SCENE3D;
            cancelPendingRotation();
            updateRotationControl();
            if (_rotationEnabled) restartRotationAfterReset();
        });

        App.toggleGlobeRotation = function () {
            if (_morphing || scene.mode !== Cesium.SceneMode.SCENE3D) return false;
            _rotationEnabled = !_rotationEnabled;
            if (_rotationEnabled) restartRotationAfterReset();
            else cancelPendingRotation();
            updateRotationControl();
            return _rotationEnabled;
        };

        // ── 任何实质性用户操作 → 停止自转 ──
        // 在 canvas 上以 capture 阶段注册，确保早于 Cesium 内部处理
        var canvas = App.viewer.scene.canvas;
        canvas.addEventListener("mousedown", resetIdleTimer, true);
        canvas.addEventListener("wheel", resetIdleTimer, true);
        canvas.addEventListener("touchstart", resetIdleTimer, true);
        canvas.addEventListener("touchmove", resetIdleTimer, true);
        // 键盘在 document 上（canvas 不接收键盘事件）
        window.addEventListener("keydown", resetIdleTimer);

        // 相机拖拽/飞行动画：排除自转引起的 moveStart/moveEnd
        App.viewer.camera.moveStart.addEventListener(function () {
            if (_selfRotating) return;
            resetIdleTimer();
        });
        App.viewer.camera.moveEnd.addEventListener(function () {
            if (_selfRotating) return;
            resetIdleTimer();
        });

        // 暴露控制接口
        App._startAutoRotation = startRotation;
        App._stopAutoRotation = stopRotation;
        App._resetAutoRotationIdle = resetIdleTimer;
        App._restartRotationAfterReset = restartRotationAfterReset;

        // 等初始 flyTo 动画结束后再启动空闲检测（避免与 moveEnd 竞态）
        updateRotationControl();
        setTimeout(resetIdleTimer, 3500);
        console.log("[mapConfig] 地球自动旋转已就绪（" + (IDLE_TIMEOUT / 1000)
            + "s 空闲, 高度 > " + (WIDE_VIEW_HEIGHT / 1000) + "km 时启动）");
    })();

})();
