/* 浮动窗口统一拖动：只从标题栏开始，表单和按钮继续使用原有交互。 */
var App = window.App || {};

(function () {
    "use strict";

    var bound = new WeakSet();
    var active = null;
    var topZIndex = 10000;
    var windows = [
        ["radiationReadPanel", ".radiation-read-head"],
        ["priorityTargetManagerPanel", ".priority-target-manager-head"],
        ["radiationDetailPanel", ".radiation-detail-head"],
        ["radiationRawPanel", ".radiation-raw-head"],
        ["satControlRail", ".rail-title"],
        ["overviewPanel", ".overview-head"],
        ["detailPanel", ".detail-header"],
        ["plotManagerPanel", ".pm-header"],
        ["replayPanel", ".rp-header"],
        ["drawerPlot", ".drawer-header"],
        ["drawerMilplot", ".drawer-header"],
        ["missionTimeline", ".timeline-top"],
        ["aiChatPanel", ".ai-chat-header", ".ai-chat-card"]
    ];

    function clamp(value, lower, upper) {
        return Math.max(lower, Math.min(value, upper));
    }

    function viewportPosition(element, x, y, width, height) {
        var left = clamp(x, 0, Math.max(0, window.innerWidth - width));
        var top = clamp(y, 0, Math.max(0, window.innerHeight - height));
        element.style.position = "fixed";
        element.style.left = left + "px";
        element.style.top = top + "px";
        element.style.right = "auto";
        element.style.bottom = "auto";
        element.style.transform = "none";
        element.classList.add("drag-positioned");
        element.dataset.dragWidth = String(width);
        element.dataset.dragHeight = String(height);
        // 移动后的长列表仍在窗口内滚动，不让标题栏被推到屏幕外。
        if (element.id === "satControlRail")
            element.style.maxHeight = Math.max(80, window.innerHeight - top - 8) + "px";
        return { left: left, top: top };
    }

    function placeActive(x, y) {
        var position = viewportPosition(active.movable, x, y, active.width, active.height);
        // 卫星总览和详情是同一信息窗口的两个视图，切换时保持拖动位置。
        if (active.owner.id === "overviewPanel" || active.owner.id === "detailPanel") {
            var peerId = active.owner.id === "overviewPanel" ? "detailPanel" : "overviewPanel";
            var peer = document.getElementById(peerId);
            if (peer) {
                peer.style.zIndex = active.owner.style.zIndex;
                viewportPosition(peer, position.left, position.top, active.width, active.height);
            }
        }
    }

    function finish(event) {
        if (!active || (event && event.pointerId != null && event.pointerId !== active.pointerId)) return;
        active.movable.style.transition = active.previousTransition;
        active = null;
    }

    function bind(owner, handleSelector, movableSelector) {
        if (!owner || bound.has(owner)) return;
        var handle = owner.querySelector(handleSelector);
        var movable = movableSelector ? owner.querySelector(movableSelector) : owner;
        if (!handle || !movable) return;
        bound.add(owner);
        handle.classList.add("draggable-window-handle");
        handle.addEventListener("pointerdown", function (event) {
            if (event.pointerType === "mouse" && event.button !== 0) return;
            if (event.target.closest("button, input, select, textarea, a, [role='button'], [data-no-drag]")) return;
            var rect = movable.getBoundingClientRect();
            if (!rect.width || !rect.height) return;
            finish();
            active = { owner: owner, movable: movable, width: rect.width, height: rect.height,
                left: rect.left, top: rect.top, startX: event.clientX, startY: event.clientY,
                pointerId: event.pointerId, started: false, previousTransition: movable.style.transition };
            owner.style.zIndex = String(++topZIndex);
        });
    }

    window.addEventListener("pointermove", function (event) {
        if (!active || event.pointerId !== active.pointerId) return;
        var dx = event.clientX - active.startX, dy = event.clientY - active.startY;
        if (!active.started) {
            if (Math.abs(dx) + Math.abs(dy) < 4) return;
            active.started = true;
            active.movable.style.transition = "none";
            // 时间轴原本由 left/right 撑满，移动前保留它的当前宽度。
            if (active.movable.id === "missionTimeline")
                active.movable.style.width = active.width + "px";
        }
        event.preventDefault();
        placeActive(active.left + dx, active.top + dy);
    }, { passive: false });
    window.addEventListener("pointerup", finish);
    window.addEventListener("pointercancel", finish);
    window.addEventListener("blur", finish);
    window.addEventListener("resize", function () {
        document.querySelectorAll(".drag-positioned").forEach(function (element) {
            var rect = element.getBoundingClientRect();
            var width = rect.width || Number(element.dataset.dragWidth);
            var height = rect.height || Number(element.dataset.dragHeight);
            if (element.id === "missionTimeline" && rect.width > window.innerWidth - 16) {
                element.style.width = Math.max(100, window.innerWidth - 16) + "px";
                rect = element.getBoundingClientRect();
                width = rect.width;
            }
            if (width && height) viewportPosition(element,
                rect.width ? rect.left : Number.parseFloat(element.style.left),
                rect.height ? rect.top : Number.parseFloat(element.style.top), width, height);
        });
    });

    function install() {
        windows.forEach(function (entry) {
            bind(document.getElementById(entry[0]), entry[1], entry[2]);
        });
        // 标绘属性对话框是动态创建的，同样允许拖动其标题栏。
        var observer = new MutationObserver(function () {
            document.querySelectorAll(".pm-props-dialog").forEach(function (dialog) {
                bind(dialog, ".pm-pp-header");
            });
        });
        observer.observe(document.body, { childList: true });
    }

    App.makeDraggable = function (panelId, headerSelector) {
        bind(document.getElementById(panelId), headerSelector || ".sp-header,.detail-header");
    };
    if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", install);
    else install();
})();
