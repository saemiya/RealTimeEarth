/* ========================================
   backendBtn.js — "发送至后端" 按钮    仅测试使用现在废弃

   职责：
     1. 获取当前视口中心坐标（相机对准的地球位置）
     2. 将坐标及相机姿态打包为 JSON，POST 到 Qt 后端（端口 9090）
     3. 每 5 秒检测后端在线状态并更新按钮颜色
     4. 显示操作结果状态提示

   依赖：mapConfig.js（App.viewer）
   产出：无（自绑定 DOM 事件）
   ======================================== */

var App = window.App || {};

(function () {
    // 等待 viewer 就绪
    var initTimer = setInterval(function () {
        if (!App.viewer) return;
        clearInterval(initTimer);
        setup();
    }, 50);

    function setup() {
        var btnSend     = document.getElementById("btnSendBackend");
        var statusDiv   = document.getElementById("backendStatus");
        var BACKEND_URL = "http://localhost:9090";  // Qt 后端地址

        /**
         * 显示状态提示（4 秒后自动消失）
         * @param {string} msg  — 提示文本
         * @param {boolean} isOk — true=绿色成功，false=红色失败
         */
        function showStatus(msg, isOk) {
            statusDiv.style.display = "block";
            statusDiv.style.color   = isOk ? "#66bb6a" : "#ef5350";
            statusDiv.textContent   = msg;
            setTimeout(function () {
                statusDiv.style.display = "none";
            }, 4000);
        }

        /**
         * 检测后端是否在线（ping）
         *   在线 → 按钮变绿
         *   离线 → 按钮变红
         */
        async function checkBackend() {
            try {
                var resp = await fetch(BACKEND_URL + "/api/ping");
                await resp.json();
                btnSend.style.borderColor = "rgba(102, 187, 106, 0.6)";  // 绿色边框
                btnSend.style.color       = "#66bb6a";
                return true;
            } catch (e) {
                btnSend.style.borderColor = "rgba(239, 83, 80, 0.4)";    // 红色边框
                btnSend.style.color       = "#ef5350";
                return false;
            }
        }
        setInterval(checkBackend, 5000);  // 每 5 秒检测一次
        checkBackend();                    // 立即检测一次

        /**
         * 点击发送按钮
         *   1. 通过 pickEllipsoid 获取屏幕中心的椭球面交点
         *   2. 转换为经纬度 + 高度
         *   3. 附加相机朝向信息，POST 到后端
         */
        btnSend.addEventListener("click", async function () {
            // 获取视口中心的地球坐标
            var center = App.viewer.camera.pickEllipsoid(
                new Cesium.Cartesian2(
                    App.viewer.scene.canvas.width  / 2,
                    App.viewer.scene.canvas.height / 2
                )
            );

            // 如果视口未对准地球（例如看向太空），返回 undefined
            if (!Cesium.defined(center)) {
                showStatus("⚠️ 无法获取地球坐标，请确保视口朝向地球", false);
                return;
            }

            // 笛卡尔坐标 → 经纬高
            var cartographic = Cesium.Cartographic.fromCartesian(center);

            // 构造发送体
            var payload = {
                type: "camera_center",
                lng: Cesium.Math.toDegrees(cartographic.longitude),
                lat: Cesium.Math.toDegrees(cartographic.latitude),
                alt: cartographic.height,
                timestamp: new Date().toISOString(),
                cameraHeading: App.viewer.camera.heading,
                cameraPitch:   App.viewer.camera.pitch,
                cameraRoll:    App.viewer.camera.roll,
            };

            // 发送
            btnSend.textContent = "⏳ 发送中...";
            btnSend.disabled = true;

            try {
                var resp = await fetch(BACKEND_URL + "/api/data", {
                    method: "POST",
                    headers: { "Content-Type": "application/json" },
                    body: JSON.stringify(payload),
                });
                var result = await resp.json();
                showStatus("✅ " + result.message, true);
            } catch (e) {
                showStatus("❌ 连接后端失败！请确认 Qt 后端已启动 (端口 9090)", false);
            }

            btnSend.textContent = "⚡ 发送至后端";
            btnSend.disabled = false;
        });
    }

})();
