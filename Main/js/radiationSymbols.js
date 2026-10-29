/* 辐射源军标：按数据库设备类别绘制简洁矢量符号，不依赖外部图片或字体。 */
var App = window.App || {};

(function () {
    "use strict";

    var labels = { aircraft: "AIR", helicopter: "HEL", uav: "UAV", vessel: "SEA",
        usv: "USV", ground_radar: "RAD", satellite: "SAT", unknown: "?" };

    function line(ctx, points, closed) {
        ctx.beginPath();
        ctx.moveTo(points[0][0], points[0][1]);
        for (var i = 1; i < points.length; i++) ctx.lineTo(points[i][0], points[i][1]);
        if (closed) ctx.closePath();
        ctx.stroke();
    }

    function drawAircraft(ctx) {
        line(ctx, [[0, -20], [3, -5], [20, 4], [20, 8], [3, 5], [2, 17], [8, 21],
            [8, 23], [0, 20], [-8, 23], [-8, 21], [-2, 17], [-3, 5], [-20, 8],
            [-20, 4], [-3, -5]], true);
    }

    function drawHelicopter(ctx) {
        line(ctx, [[-19, -16], [19, -16]]);
        line(ctx, [[0, -16], [0, -8]]);
        ctx.beginPath(); ctx.ellipse(0, 0, 12, 8, 0, 0, Math.PI * 2); ctx.stroke();
        line(ctx, [[-12, 0], [-22, -2], [-22, 6]]);
        line(ctx, [[-9, 10], [9, 10]]);
        line(ctx, [[-15, 13], [15, 13]]);
    }

    function drawUav(ctx) {
        line(ctx, [[0, -18], [2, -5], [20, 0], [20, 4], [3, 3], [2, 16],
            [8, 20], [0, 18], [-8, 20], [-2, 16], [-3, 3], [-20, 4], [-20, 0], [-2, -5]], true);
        ctx.beginPath(); ctx.arc(0, -8, 2, 0, Math.PI * 2); ctx.stroke();
    }

    function drawVessel(ctx, unmanned) {
        line(ctx, [[-21, 6], [20, 6], [13, 16], [-13, 16]], true);
        line(ctx, [[-10, 6], [-7, -4], [9, -4], [12, 6]]);
        line(ctx, [[0, -4], [0, -16]]);
        if (unmanned) {
            ctx.beginPath(); ctx.arc(0, -17, 2, 0, Math.PI * 2); ctx.stroke();
            line(ctx, [[-7, -13], [-4, -17], [-7, -21]]);
            line(ctx, [[7, -13], [4, -17], [7, -21]]);
        } else line(ctx, [[-17, -1], [-13, -1]]);
    }

    function drawRadar(ctx) {
        ctx.beginPath(); ctx.arc(0, -3, 14, Math.PI * 0.08, Math.PI * 0.92); ctx.stroke();
        line(ctx, [[-13, 1], [0, 6], [13, 1]]);
        line(ctx, [[0, 6], [0, 18], [-13, 18], [13, 18]]);
        line(ctx, [[0, -3], [12, -17]]);
        ctx.beginPath(); ctx.arc(13, -18, 2, 0, Math.PI * 2); ctx.stroke();
    }

    function drawSatellite(ctx) {
        ctx.strokeRect(-7, -8, 14, 16);
        ctx.strokeRect(-23, -6, 13, 12);
        ctx.strokeRect(10, -6, 13, 12);
        line(ctx, [[-10, 0], [-7, 0]]);
        line(ctx, [[7, 0], [10, 0]]);
        line(ctx, [[-3, -8], [0, -16], [3, -8]]);
        ctx.beginPath(); ctx.arc(0, -17, 2, 0, Math.PI * 2); ctx.stroke();
    }

    function drawShape(ctx, category) {
        ctx.save();
        ctx.translate(36, 34);
        ctx.strokeStyle = "#f2f9ff";
        ctx.lineWidth = 2.3;
        ctx.lineJoin = "round";
        ctx.lineCap = "round";
        if (category === "aircraft") drawAircraft(ctx);
        else if (category === "helicopter") drawHelicopter(ctx);
        else if (category === "uav") drawUav(ctx);
        else if (category === "vessel") drawVessel(ctx, false);
        else if (category === "usv") drawVessel(ctx, true);
        else if (category === "ground_radar") drawRadar(ctx);
        else if (category === "satellite") drawSatellite(ctx);
        else {
            line(ctx, [[0, -18], [18, 0], [0, 18], [-18, 0]], true);
            ctx.fillStyle = "#f2f9ff";
            ctx.font = "bold 22px sans-serif";
            ctx.textAlign = "center";
            ctx.fillText("?", 0, 8);
        }
        ctx.restore();
    }

    // 统一外框、类别缩写和分组号便于在密集点云中辨认同类设备。
    App.createRadiationMilitarySymbol = function (sourceId, category, accent) {
        category = category === "ship" ? "vessel" : category;
        if (!labels[category]) category = "unknown";
        var canvas = document.createElement("canvas");
        canvas.width = 72; canvas.height = 72;
        var ctx = canvas.getContext("2d");
        ctx.fillStyle = "rgba(10, 24, 37, 0.9)";
        ctx.fillRect(5, 5, 62, 62);
        ctx.strokeStyle = accent;
        ctx.lineWidth = 2;
        ctx.shadowColor = accent;
        ctx.shadowBlur = 9;
        line(ctx, [[5, 20], [5, 5], [20, 5]]);
        line(ctx, [[52, 5], [67, 5], [67, 20]]);
        line(ctx, [[5, 52], [5, 67], [20, 67]]);
        line(ctx, [[52, 67], [67, 67], [67, 52]]);
        ctx.shadowBlur = 0;
        drawShape(ctx, category);
        ctx.fillStyle = accent;
        ctx.font = "bold 9px sans-serif";
        ctx.textAlign = "left";
        ctx.fillText(labels[category], 10, 62);
        ctx.textAlign = "right";
        ctx.fillText(String(sourceId), 63, 62);
        return canvas;
    };
})();
