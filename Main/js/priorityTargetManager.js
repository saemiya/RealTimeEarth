/* 当前文件重点目标管理：页面只提交表单，筛选、校验、修改与审计均由 Qt 后端完成。 */
var App = window.App || {};

(function () {
    "use strict";
    var targets = [];
    var selectedTargetId = 0;
    var loadVersion = 0;
    var saving = false;
    var typeNames = { aircraft: "飞机", ship: "舰船", uav: "无人机", usv: "无人水面艇",
        helicopter: "直升机", satellite: "卫星", ground_radar: "地面雷达", unknown: "未知" };
    var priorityNames = { high: "高", medium: "中", low: "低" };

    function el(id) { return document.getElementById(id); }
    function status(message) { el("priorityTargetManagerStatus").textContent = message; }
    function selectedTarget() {
        return targets.find(function (target) { return target.targetId === selectedTargetId; });
    }
    async function request(url, method, data) {
        var response = await fetch(url, { method: method || "GET", cache: "no-store",
            headers: data ? { "Content-Type": "application/json", "X-GIS-Request": "1" } : { "X-GIS-Request": "1" },
            body: data ? JSON.stringify(data) : undefined });
        var json = await response.json();
        if (!response.ok) throw new Error(json.error || "HTTP " + response.status);
        return json;
    }

    function selectTarget(targetId) {
        selectedTargetId = targetId;
        var target = selectedTarget();
        var form = el("priorityTargetManagerForm");
        form.hidden = !target;
        Array.prototype.forEach.call(el("priorityTargetManagerList").querySelectorAll("button"), function (button) {
            button.classList.toggle("active", Number(button.dataset.targetId) === targetId);
        });
        if (!target) return;
        el("priorityTargetManagerTitle").textContent = "#" + target.targetId + " · " + target.name;
        el("priorityTargetManagerMeta").textContent = (typeNames[target.category] || target.category) +
            " · 本文件 " + target.fileObservationCount + " 组 / 全部 " + target.observationCount + " 组";
        var image = el("priorityTargetManagerImage");
        image.hidden = !target.imageId;
        if (target.imageId) {
            image.onerror = function () { image.hidden = true; };
            image.src = "/api/radiation/image?id=" + encodeURIComponent(target.imageId);
        } else image.removeAttribute("src");
        el("priorityTargetManagerName").value = target.name;
        el("priorityTargetManagerPriority").value = target.priority;
        el("priorityTargetManagerNotes").value = target.notes;
        el("priorityTargetManagerReason").value = "";
    }

    function renderTargets() {
        var list = el("priorityTargetManagerList");
        list.textContent = "";
        if (!targets.length) {
            list.textContent = "当前文件尚无已入库的重点目标。请先选中辐射源组，完成人工复核后加入重点目标库。";
            el("priorityTargetManagerForm").hidden = true;
            selectedTargetId = 0;
            return;
        }
        targets.forEach(function (target) {
            var row = document.createElement("button");
            row.type = "button";
            row.className = "priority-target-manager-row";
            row.dataset.targetId = String(target.targetId);
            var name = document.createElement("strong"), count = document.createElement("small");
            name.textContent = "#" + target.targetId + " · " + target.name;
            count.textContent = (priorityNames[target.priority] || target.priority) + " · " +
                target.fileObservationCount + " 组";
            row.appendChild(name); row.appendChild(count);
            row.addEventListener("click", function () { selectTarget(target.targetId); });
            list.appendChild(row);
        });
        selectTarget(targets.some(function (target) { return target.targetId === selectedTargetId; }) ?
            selectedTargetId : targets[0].targetId);
    }

    App.refreshPriorityTargetManager = async function () {
        if (el("priorityTargetManagerPanel").hidden) return;
        var version = ++loadVersion;
        var sha256 = App.currentRadiationSha256;
        el("priorityTargetManagerFile").textContent = App.currentRadiationFileName || "请先读取辐射源文件";
        if (!sha256) {
            targets = []; selectedTargetId = 0;
            el("priorityTargetManagerList").textContent = "请先通过“读取数据”打开辐射源文件。";
            el("priorityTargetManagerForm").hidden = true;
            status("仅显示当前文件已入库的重点目标。");
            return;
        }
        targets = [];
        selectedTargetId = 0;
        el("priorityTargetManagerList").textContent = "正在读取目标列表…";
        el("priorityTargetManagerForm").hidden = true;
        status("正在从数据库读取当前文件的重点目标…");
        try {
            var result = await request("/api/radiation/targets?sha256=" + encodeURIComponent(sha256));
            if (version !== loadVersion || sha256 !== App.currentRadiationSha256) return;
            targets = result.targets;
            renderTargets();
            status("已读取 " + targets.length + " 个重点目标。修改会写入数据库并记录原因。");
        } catch (error) {
            if (version === loadVersion) status("读取失败：" + error.message);
        }
    };

    App.togglePriorityTargetManager = function (force) {
        var panel = el("priorityTargetManagerPanel");
        var open = typeof force === "boolean" ? force : panel.hidden;
        if (open) {
            App.toggleRadiationReadPanel(false);
            App.closeRadiationDetail();
        }
        panel.hidden = !open;
        el("btnPriorityTargetManager").classList.toggle("active", open);
        el("btnPriorityTargetManager").setAttribute("aria-expanded", String(open));
        if (open) App.refreshPriorityTargetManager();
        else ++loadVersion;
    };

    App.savePriorityTargetEdit = async function (event) {
        event.preventDefault();
        if (saving) return;
        var target = selectedTarget(), sha256 = App.currentRadiationSha256;
        if (!target || !sha256) { status("请先读取文件并选择目标。"); return; }
        var name = el("priorityTargetManagerName").value.trim();
        var priority = el("priorityTargetManagerPriority").value;
        var notes = el("priorityTargetManagerNotes").value.trim();
        var editor = el("priorityTargetManagerEditor").value.trim();
        var reason = el("priorityTargetManagerReason").value.trim();
        if (!name || !editor || !reason) { status("请填写目标名称、修改人和修改原因。"); return; }
        if (name === target.name && priority === target.priority && notes === target.notes) {
            status("目标资料没有变化。"); return;
        }
        saving = true;
        el("priorityTargetManagerSave").disabled = true;
        status("Qt 后端正在保存目标修改…");
        try {
            var result = await request("/api/radiation/targets/update", "POST", {
                targetId: target.targetId, fileSha256: sha256, name: name, priority: priority,
                notes: notes, editor: editor, reason: reason,
                expectedName: target.name, expectedPriority: target.priority, expectedNotes: target.notes
            });
            if (sha256 !== App.currentRadiationSha256) return;
            targets = result.targets;
            renderTargets();
            (App.currentRadiationGroups || []).forEach(function (group) {
                if (group.targetId === target.targetId) group.targetName = name;
            });
            status("重点目标 #" + target.targetId + " 已保存，修改记录已入库。");
        } catch (error) { status("保存失败：" + error.message); }
        finally { saving = false; el("priorityTargetManagerSave").disabled = false; }
    };
})();
