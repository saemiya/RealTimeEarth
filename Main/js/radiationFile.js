/* 辐射源页面仅接收 Qt 后端生成的分组、候选与轨迹样本并负责展示。 */
var App = window.App || {};

(function () {
    "use strict";
    var importVersion = 0;
    var detailVersion = 0;
    var categories = { aircraft: "飞机", ship: "舰船", vessel: "舰船", uav: "无人机", usv: "无人水面艇",
        helicopter: "直升机", satellite: "卫星", ground_radar: "地面雷达", unknown: "未知" };

    function el(id) { return document.getElementById(id); }
    function count(value) { return Number(value || 0).toLocaleString("zh-CN"); }
    function typeName(value) { return categories[value] || value || "未确定"; }
    function status(text) { el("radiationReadStatus").textContent = text; }
    function detailStatus(text) { el("radiationWorkflowStatus").textContent = text; }

    async function request(url, method, data) {
        var response = await fetch(url, { method: method || "GET", cache: "no-store",
            headers: data ? { "Content-Type": "application/json", "X-GIS-Request": "1" } : { "X-GIS-Request": "1" },
            body: data ? JSON.stringify(data) : undefined });
        var json = await response.json();
        if (!response.ok) throw new Error(json.error || "HTTP " + response.status);
        return json;
    }

    /* 原生文件选择、348 字节记录解析、SHA-256、数据库匹配与落库均由 Qt 执行。 */
    async function importFromBackend(url) {
        var version = ++importVersion;
        var progress = el("radiationReadProgress");
        progress.hidden = false;
        progress.removeAttribute("value");
        status("请在本机选择文件；Qt 正在解析并保存观测记录…");
        try {
            var result = await request(url);
            if (version !== importVersion) return;
            App.toggleRadiationRawPanel(false);
            App.currentRadiationGroups = result.groups;
            App.currentRadiationBatchId = result.batchId;
            App.currentRadiationSha256 = result.sha256;
            App.currentRadiationFileName = result.fileName;
            el("radiationFileName").textContent = result.fileName +
                (result.reused ? " · 已恢复历史记录" : " · 批次 " + result.batchId);
            App.renderLocalRadiationData(result.groups, result.totalRecords - result.invalidRecords, result.fileName);
            renderGroups(result.groups);
            // Qt 按整份文件汇总 TOA；时间轴只展示后端返回的边界并驱动点位回放。
            if (typeof App.setMissionTimelineRange === "function")
                App.setMissionTimelineRange(result.firstToa, result.lastToa);
            var matched = result.groups.filter(function (group) { return group.classificationStatus === "matched"; }).length;
            var reviewed = result.groups.filter(function (group) { return Boolean(group.reviewCategory); }).length;
            var summary = el("radiationReadSummary");
            summary.hidden = false;
            summary.textContent = result.groups.length + " 组 · " + count(result.totalRecords - result.invalidRecords) +
                " 条有效记录 · 数据库候选 " + matched + " 组 · 人工结论 " + reviewed +
                " 组 · SHA-256 " + result.sha256.slice(0, 12) + "…";
            status(result.reused ? "已按文件内容恢复历史人工结论；点击分组查看复核记录。" :
                "已由 Qt 后端读取并保存；点击辐射源组查看数据库、AI 和人工复核结果。");
            if (App.refreshPriorityTargetManager) App.refreshPriorityTargetManager();
        } catch (error) {
            if (version === importVersion) status(error.message === "已取消文件选择" ? "已取消文件选择" : "导入失败：" + error.message);
        } finally {
            if (version === importVersion) progress.hidden = true;
        }
    }

    App.importRadiationFile = function () { return importFromBackend("/api/radiation/import/select"); };
    App.importProjectRadiationFile = function () { return importFromBackend("/api/radiation/import/project"); };

    function renderGroups(groups) {
        var container = el("radiationSourceGroups");
        container.textContent = "";
        groups.forEach(function (group) {
            var row = document.createElement("div");
            row.className = "radiation-group-row";
            row.setAttribute("data-source-id", String(group.id));
            var select = document.createElement("button");
            select.type = "button";
            select.className = "radiation-group-select";
            select.setAttribute("aria-pressed", "false");
            select.title = "选择辐射源并跳转至上方 200 km";
            select.addEventListener("click", function () { App.selectRadiationSource(group.id); });
            var dot = document.createElement("i");
            dot.className = "radiation-group-dot";
            dot.style.backgroundColor = App.radiationSourceColor(group.id);
            var copy = document.createElement("span");
            copy.className = "radiation-group-copy";
            var title = document.createElement("span");
            title.className = "radiation-group-title";
            var name = document.createElement("strong");
            name.textContent = group.name || "辐射源 " + group.id;
            var total = document.createElement("span");
            total.textContent = count(group.count) + " 条";
            title.appendChild(name); title.appendChild(total);
            var metrics = document.createElement("small");
            metrics.className = "radiation-group-metrics";
            metrics.textContent = group.metrics ?
                "RF " + group.metrics.rfMHz + " MHz · PW " + group.metrics.pwNs + " ns · PRI " +
                group.metrics.priUs + " μs · DOA " + group.metrics.doaAz + "°/" + group.metrics.doaEl + "°" : "无参数";
            var classification = document.createElement("small");
            classification.className = "radiation-group-classification";
            classification.classList.toggle("unmatched", !group.reviewCategory && group.classificationStatus !== "matched");
            classification.textContent = group.reviewCategory ? "人工结论：" + typeName(group.reviewCategory) +
                (group.targetId ? " · 重点目标 #" + group.targetId : "") :
                group.classificationStatus === "matched" ? "数据库候选：" +
                    group.classification.deviceNameZh + "（" + typeName(group.classification.deviceCategory) + "）" :
                    "数据库未匹配";
            if (group.reviewCategory)
                classification.title = "版本 " + group.reviewRevision + " · " + group.reviewer +
                    " · " + group.reviewAt + " · " + group.reviewReason;
            copy.appendChild(title); copy.appendChild(metrics); copy.appendChild(classification);
            select.appendChild(dot); select.appendChild(copy); row.appendChild(select);
            var switchLabel = document.createElement("label");
            switchLabel.className = "radiation-group-switch";
            switchLabel.title = "显示或隐藏辐射源 " + group.id;
            var check = document.createElement("input");
            check.type = "checkbox"; check.value = String(group.id); check.checked = true;
            check.setAttribute("role", "switch");
            check.addEventListener("change", function () { App.setRadiationSourceVisible(group.id, check.checked); });
            var track = document.createElement("span");
            track.className = "radiation-group-switch-track";
            switchLabel.appendChild(check); switchLabel.appendChild(track); row.appendChild(switchLabel);
            container.appendChild(row);
        });
        var state = App.getRadiationLayerState();
        App.onRadiationVisibilityChanged(state.active, state.visibility);
        App.onRadiationSelectionChanged(state.selectedSourceId);
    }

    function addField(label, value) {
        var key = document.createElement("dt"), content = document.createElement("dd");
        key.textContent = label; content.textContent = String(value);
        el("radiationDetailFields").appendChild(key);
        el("radiationDetailFields").appendChild(content);
    }

    function showDetailImage(imageId, imageName, emptyText) {
        var image = el("radiationDetailImage"), empty = el("radiationDetailImageEmpty");
        // 清除上一组的加载回调，避免快速切换分组时旧图片覆盖当前人工结论。
        image.onload = null; image.onerror = null;
        image.removeAttribute("src"); image.hidden = true; empty.hidden = false;
        empty.textContent = emptyText || "该类别暂无数据库图片";
        if (!imageId) return;
        image.alt = (imageName || "已确认设备类型") + " · 数据库类别示意图";
        image.onload = function () { image.hidden = false; empty.hidden = true; };
        image.onerror = function () { image.hidden = true; empty.hidden = false;
            empty.textContent = "数据库图片读取失败"; };
        image.src = "/api/radiation/image?id=" + encodeURIComponent(imageId);
    }

    function showDetail(group) {
        var panel = el("radiationDetailPanel");
        if (App.onRadiationRawGroupChanged) App.onRadiationRawGroupChanged(group || null);
        if (!group) { panel.hidden = true; App.toggleRadiationRawPanel(false); return; }
        panel.hidden = false;
        el("radiationDetailTitle").textContent = group.name || "辐射源 " + group.id;
        el("radiationDetailType").textContent = group.reviewCategory ? "人工确认：" + typeName(group.reviewCategory) : group.classification ?
            group.classification.deviceNameZh + " · " + typeName(group.classification.deviceCategory) : "设备类型未确定";
        el("radiationDetailBadge").textContent = group.reviewCategory ? "人工结论 · 版本 " + group.reviewRevision : group.classification ?
            (group.classification.verified ? "已核实数据库特征" : "数据库候选 · 需人工复核") : "数据库未匹配";
        var candidate = group.classification;
        var sameCandidateType = candidate && (!group.reviewCategory ||
            group.reviewCategory === candidate.deviceCategory ||
            group.reviewCategory === "ship" && candidate.deviceCategory === "vessel");
        showDetailImage(group.effectiveImageId || (sameCandidateType && candidate.imageId),
            group.effectiveImageName || (sameCandidateType && candidate.deviceNameZh),
            group.reviewCategory ? "正在查询人工确认类型的数据库图片…" : "暂无匹配图片");
        el("radiationDetailFields").textContent = "";
        addField("导入批次", group.batchId || App.currentRadiationBatchId);
        addField("观测组 ID", group.observationId);
        addField("文件内组号", group.id);
        addField("记录数", count(group.count));
        addField("有效定位", count(group.located));
        if (group.centerLon !== undefined) addField("轨迹中心", group.centerLon.toFixed(4) + "° / " + group.centerLat.toFixed(4) + "°");
        if (group.metrics) {
            addField("RF", group.metrics.rfMHz + " MHz"); addField("PW", group.metrics.pwNs + " ns");
            addField("PRI", group.metrics.priUs + " μs");
            addField("DOA", group.metrics.doaAz + "° / " + group.metrics.doaEl + "°");
        }
        if (group.firstToa) addField("首次截获", new Date(group.firstToa * 1000).toLocaleString("zh-CN"));
        if (group.lastToa) addField("最新截获", new Date(group.lastToa * 1000).toLocaleString("zh-CN"));
        if (group.classification && group.classification.testedObservations)
            addField("数据库命中", group.classification.matchedObservations + " / " + group.classification.testedObservations);
        detailStatus("正在读取复核记录…");
    }

    function renderWorkflow(group, workflow) {
        group.workflow = workflow;
        group.reviewCategory = workflow.reviewCategory || "";
        group.effectiveImageId = workflow.effectiveImageId || 0;
        group.effectiveImageName = workflow.effectiveImageName || "";
        // 人工复核优先于数据库候选，军标类别随最终结论即时更新。
        if (App.setRadiationSourceCategory) App.setRadiationSourceCategory(group.id,
            group.reviewCategory || (group.classification && group.classification.deviceCategory) || "unknown");
        group.reviewRevision = workflow.reviewRevision || 0;
        group.targetId = workflow.targetId || 0;
        showDetailImage(group.effectiveImageId, group.effectiveImageName,
            group.reviewCategory ? "人工确认类型暂无数据库图片" : "暂无匹配图片");
        if (workflow.reviewCategory) {
            el("radiationDetailType").textContent = "人工确认：" + typeName(workflow.reviewCategory);
            el("radiationDetailBadge").textContent = "人工结论 · 版本 " + workflow.reviewRevision;
        }
        el("radiationDatabaseCandidate").textContent = workflow.databaseCategory ?
            typeName(workflow.databaseCategory) + " · 特征 #" + workflow.profileId : "未匹配";
        var ai = el("radiationAiCandidates");
        ai.textContent = "";
        (workflow.aiCandidates || []).forEach(function (candidate, index) {
            var item = document.createElement("div");
            item.textContent = (index + 1) + ". " + typeName(candidate.category) + " · 排序分 " +
                candidate.score + " · " + candidate.reason;
            ai.appendChild(item);
        });
        if (!ai.childNodes.length) ai.textContent = "尚未运行 AI 识别";
        el("radiationAiModel").textContent = workflow.aiModel ? "模型：" + workflow.aiModel +
            " · 排序分不是概率" : "";
        el("radiationReviewCategory").value = workflow.reviewCategory || workflow.databaseCategory || "unknown";
        el("radiationReviewRevision").textContent = workflow.reviewRevision;
        el("radiationReviewResult").textContent = workflow.reviewCategory ?
            typeName(workflow.reviewCategory) + " · " + workflow.reviewer + " · " + workflow.reviewReason : "尚未人工复核";
        var history = el("radiationReviewHistory");
        history.textContent = "";
        (workflow.reviewHistory || []).forEach(function (decision) {
            var item = document.createElement("div");
            item.textContent = "版本 " + decision.revision + " · " + typeName(decision.category) +
                " · " + decision.reviewer + " · " + decision.at + " · " + decision.reason;
            history.appendChild(item);
        });
        el("radiationTargetButton").disabled = !workflow.reviewCategory || Boolean(workflow.targetId);
        detailStatus(workflow.targetId ? "已加入重点目标库：#" + workflow.targetId : "");
        var row = el("radiationSourceGroups").querySelector('[data-source-id="' + group.id + '"] .radiation-group-classification');
        if (row) {
            row.classList.toggle("unmatched", !workflow.reviewCategory && !workflow.databaseCategory);
            if (workflow.reviewCategory) row.textContent = "人工结论：" + typeName(workflow.reviewCategory) +
                (workflow.targetId ? " · 重点目标 #" + workflow.targetId : "");
        }
    }

    App.onRadiationSelectionChanged = async function (selectedId) {
        var version = ++detailVersion;
        var rows = el("radiationSourceGroups").querySelectorAll(".radiation-group-row");
        var selectedRow = null;
        for (var i = 0; i < rows.length; ++i) {
            var chosen = Number(rows[i].getAttribute("data-source-id")) === selectedId;
            rows[i].classList.toggle("radiation-group-selected", chosen);
            rows[i].querySelector(".radiation-group-select").setAttribute("aria-pressed", String(chosen));
            if (chosen) selectedRow = rows[i];
        }
        if (selectedRow) selectedRow.scrollIntoView({ block: "nearest" });
        var group = (App.currentRadiationGroups || []).find(function (item) { return Number(item.id) === selectedId; });
        showDetail(group);
        if (!group || !group.observationId) return;
        try {
            var workflow = await request("/api/radiation/workflow?observationId=" + encodeURIComponent(group.observationId));
            if (version === detailVersion) renderWorkflow(group, workflow);
        } catch (error) { if (version === detailVersion) detailStatus("复核记录读取失败：" + error.message); }
    };

    App.onRadiationVisibilityChanged = function (active, visibility) {
        var checks = el("radiationSourceGroups").querySelectorAll('input[type="checkbox"]');
        var selected = 0;
        visibility.forEach(function (show) { if (show) ++selected; });
        for (var i = 0; i < checks.length; ++i) {
            var check = checks[i], shown = visibility.get(Number(check.value)) !== false;
            check.checked = active && shown;
            check.parentNode.parentNode.classList.toggle("radiation-group-muted", !active || !shown);
        }
        var summary = el("radiationVisibilitySummary");
        summary.hidden = !visibility.size;
        summary.textContent = active ? "当前显示 " + selected + " / " + visibility.size + " 组辐射源" : "全部隐藏";
    };

    App.toggleRadiationReadPanel = function (force) {
        var panel = el("radiationReadPanel"), open = typeof force === "boolean" ? force : panel.hidden;
        if (open && App.togglePriorityTargetManager) App.togglePriorityTargetManager(false);
        panel.hidden = !open;
        el("btnReadRadiationData").classList.toggle("active", open);
        el("btnReadRadiationData").setAttribute("aria-expanded", String(open));
    };
    App.closeRadiationDetail = function () {
        el("radiationDetailPanel").hidden = true;
        App.toggleRadiationRawPanel(false);
    };

    function selectedGroup() {
        var id = App.getRadiationLayerState().selectedSourceId;
        return (App.currentRadiationGroups || []).find(function (group) { return group.id === id; });
    }

    App.requestRadiationAi = async function () {
        var group = selectedGroup(); if (!group) return;
        detailStatus("Qt 后端正在请求 AI 候选…");
        try {
            var result = await request("/api/radiation/ai", "POST", { observationId: group.observationId });
            if (selectedGroup() === group) renderWorkflow(group, result);
        } catch (error) { detailStatus("AI 识别失败：" + error.message); }
    };

    App.submitRadiationReview = async function () {
        var group = selectedGroup(); if (!group || !group.workflow) return;
        var reviewer = el("radiationReviewer").value.trim(), reason = el("radiationReviewReason").value.trim();
        if (!reviewer || !reason) { detailStatus("请填写复核人和修改依据"); return; }
        try {
            var result = await request("/api/radiation/review", "POST", { observationId: group.observationId,
                category: el("radiationReviewCategory").value, reviewer: reviewer, reason: reason,
                expectedRevision: group.workflow.reviewRevision });
            if (selectedGroup() === group) renderWorkflow(group, result);
            detailStatus("人工复核已保存");
        } catch (error) { detailStatus("复核保存失败：" + error.message); }
    };

    App.addPriorityTarget = async function () {
        var group = selectedGroup(); if (!group || !group.workflow || !group.workflow.reviewCategory) return;
        var name = el("radiationTargetName").value.trim();
        var createdBy = el("radiationReviewer").value.trim();
        if (!name || !createdBy) { detailStatus("请填写目标名称和操作人"); return; }
        try {
            var target = await request("/api/radiation/targets", "POST", { observationId: group.observationId,
                name: name, priority: el("radiationTargetPriority").value,
                notes: el("radiationTargetNotes").value.trim(), createdBy: createdBy });
            group.workflow.targetId = target.targetId;
            renderWorkflow(group, group.workflow);
            detailStatus("已加入重点目标库：#" + target.targetId);
            if (App.refreshPriorityTargetManager) App.refreshPriorityTargetManager();
        } catch (error) { detailStatus("重点目标保存失败：" + error.message); }
    };

    App.showPriorityTargets = async function (forceOpen) {
        var panel = el("radiationTargetList");
        panel.hidden = forceOpen === true ? false : !panel.hidden;
        if (panel.hidden) return;
        panel.textContent = "正在读取重点目标库…";
        try {
            var result = await request("/api/radiation/targets");
            panel.textContent = "";
            result.targets.forEach(function (target) {
                var row = document.createElement("div");
                row.textContent = "#" + target.targetId + " · " + target.name + " · " +
                    typeName(target.category) + " · " + target.priority +
                    " · " + target.observationCount + " 组观测";
                var group = selectedGroup();
                if (group && group.workflow && group.workflow.reviewCategory === target.category && !group.workflow.targetId) {
                    var link = document.createElement("button");
                    link.type = "button";
                    link.textContent = "确认关联当前组";
                    link.title = "仅类型相同；请人工核对轨迹与时间后再关联";
                    link.addEventListener("click", async function () {
                        try {
                            await request("/api/radiation/targets/link", "POST", {
                                targetId: target.targetId, observationId: group.observationId });
                            group.workflow.targetId = target.targetId;
                            if (selectedGroup() === group) renderWorkflow(group, group.workflow);
                            detailStatus("已关联到重点目标 #" + target.targetId);
                            if (App.refreshPriorityTargetManager) App.refreshPriorityTargetManager();
                            App.showPriorityTargets(true);
                        } catch (error) { detailStatus("关联失败：" + error.message); }
                    });
                    row.appendChild(link);
                }
                panel.appendChild(row);
            });
            if (!result.targets.length) panel.textContent = "重点目标库为空";
        } catch (error) { panel.textContent = "读取失败：" + error.message; }
    };
})();
