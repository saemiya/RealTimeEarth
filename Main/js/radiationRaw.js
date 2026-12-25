/* 原始记录表格仅显示 Qt 按 RadiationSourceDesc 解码的分页结果。 */
var App = window.App || {};

(function () {
    "use strict";

    var currentGroup = null;
    var page = 1, pageSize = 30, totalPages = 1, requestVersion = 0;
    var sections = [
        ["记录与截获", "header", [["startCode", "起始码"], ["sourceIndex", "辐射源序号"],
            ["batchNumber", "合批批号"], ["firstInterceptTime", "首次截获 UTC(s)"],
            ["latestInterceptTime", "最新截获 UTC(s)"], ["processStartSecond", "处理起始秒低16位"],
            ["processStartMs", "处理起始毫秒"], ["processEndSecond", "处理结束秒低16位"],
            ["processEndMs", "处理结束毫秒"], ["interceptCount", "截获次数"],
            ["signalPower", "信号功率原值 (dBm)"], ["sourceFlag", "来源标记"],
            ["targetType", "目标类型标记"]]],
        ["射频 RF", "rf", [["type", "射频类型"], ["count", "射频个数"],
            ["pulseCount", "脉组内脉冲数"], ["nominal", "标称值 (0.1 MHz)"],
            ["upper", "上限 (0.1 MHz)"], ["lower", "下限 (0.1 MHz)"],
            ["values", "射频值[8] (0.1 MHz)"]]],
        ["重复间隔 PRI", "pri", [["type", "PRI 类型"], ["count", "PRI 个数"],
            ["pulseCount", "脉组内脉冲数"], ["nominal", "标称值 (ns)"],
            ["upper", "上限 (ns)"], ["lower", "下限 (ns)"], ["values", "PRI 值[32] (ns)"]]],
        ["脉宽 PW", "pw", [["type", "PW 类型"], ["count", "PW 个数"],
            ["pulseCount", "脉组内脉冲数"], ["nominal", "标称值 (ns)"],
            ["upper", "上限 (ns)"], ["lower", "下限 (ns)"], ["values", "脉宽值[8] (ns)"]]],
        ["脉宽后字段", "postPw", [["reserved2", "备份2"], ["reserved3", "备份3"],
            ["reserved4", "备份4[2]"], ["interceptPulseCount", "截获脉冲个数"]]],
        ["测向", "direction", [["azimuth", "方位角 (0.1°)"], ["elevation", "俯仰角 (0.1°)"]]],
        ["定位信息", "location", [["valid", "定位有效标记"], ["type", "定位方式"],
            ["reserved0", "备份[2]"], ["longitude", "经度 (10⁻⁶°)"],
            ["latitude", "纬度 (10⁻⁶°)"], ["altitude", "高度 (m)"],
            ["error", "定位误差[3] (m)"], ["reserved1", "预留[4]"]]],
        ["信号质量要素", "quality", [["azimuthRmsError", "方位角均方根误差 (0.1°)"],
            ["elevationRmsError", "俯仰角均方根误差 (0.1°)"],
            ["amplitudeRmsError", "幅度均方根误差 (0.5 dB)"],
            ["rfRmsError", "射频均方根误差 (0.1 MHz)"],
            ["priRmsError", "PRI 均方根误差 (ns)"],
            ["pulseWidthRmsError", "脉宽均方根误差 (ns)"],
            ["signalConfidence", "信号置信度"]]],
        ["记录结束", "tail", [["reserved5", "备份[2]"], ["endCode", "终止码"]]]
    ];

    function el(id) { return document.getElementById(id); }

    function valueText(key, value) {
        if (value === null || value === undefined) return "—";
        if (Array.isArray(value)) return value.map(function (item, index) {
            return index + ":" + item;
        }).join(" · ");
        if ((key === "firstInterceptTime" || key === "latestInterceptTime") && Number(value) > 0)
            return value + " · " + new Date(Number(value) * 1000).toLocaleString("zh-CN");
        return String(value);
    }

    function addTextCell(row, tagName, value) {
        var cell = document.createElement(tagName);
        cell.textContent = value;
        row.appendChild(cell);
        return cell;
    }

    function renderTable(records) {
        var body = el("radiationRawBody");
        body.textContent = "";
        var table = document.createElement("table"), head = document.createElement("thead");
        var sectionRow = document.createElement("tr"), fieldRow = document.createElement("tr");
        table.className = "radiation-raw-table";
        var numberHead = addTextCell(sectionRow, "th", "文件记录号");
        numberHead.rowSpan = 2;
        numberHead.scope = "col";
        sections.forEach(function (section) {
            var heading = addTextCell(sectionRow, "th", section[0]);
            heading.colSpan = section[2].length;
            section[2].forEach(function (field) {
                var fieldHead = addTextCell(fieldRow, "th", field[1]);
                fieldHead.scope = "col";
            });
        });
        var bytesHeading = addTextCell(sectionRow, "th", "原始字节");
        bytesHeading.rowSpan = 2;
        bytesHeading.scope = "col";
        head.appendChild(sectionRow); head.appendChild(fieldRow); table.appendChild(head);
        var rows = document.createElement("tbody");
        records.forEach(function (record) {
            var row = document.createElement("tr");
            var recordNumber = addTextCell(row, "th", String(record.recordNumber));
            recordNumber.scope = "row";
            sections.forEach(function (section) {
                var values = record[section[1]] || {};
                section[2].forEach(function (field) {
                    var cell = addTextCell(row, "td", valueText(field[0], values[field[0]]));
                    if (Array.isArray(values[field[0]])) cell.className = "radiation-raw-array";
                });
            });
            var bytes = document.createElement("td"), details = document.createElement("details");
            var summary = document.createElement("summary"), code = document.createElement("code");
            summary.textContent = "查看 348 字节";
            code.textContent = record.hex || "";
            details.appendChild(summary); details.appendChild(code); bytes.appendChild(details); row.appendChild(bytes);
            rows.appendChild(row);
        });
        table.appendChild(rows); body.appendChild(table);
        body.scrollTop = 0;
    }

    function updatePager() {
        var firstPage = page <= 1, lastPage = page >= totalPages;
        el("radiationRawFirst").disabled = firstPage;
        el("radiationRawPrev").disabled = firstPage;
        el("radiationRawNext").disabled = lastPage;
        el("radiationRawLast").disabled = lastPage;
        el("radiationRawPageInput").value = String(page);
        el("radiationRawPageInput").max = String(totalPages);
        el("radiationRawPageCount").textContent = "/ " + totalPages + " 页";
    }

    async function loadPage(targetPage) {
        if (!currentGroup || el("radiationRawPanel").hidden) return;
        var group = currentGroup, version = ++requestVersion;
        var batchId = App.currentRadiationBatchId, sha256 = App.currentRadiationSha256;
        if (!batchId || !sha256) {
            el("radiationRawBody").textContent = "请先读取辐射源文件。";
            return;
        }
        el("radiationRawSummary").textContent = "正在从 Qt 后端读取第 " + targetPage + " 页…";
        el("radiationRawBody").textContent = "正在读取原始记录…";
        var query = "batchId=" + encodeURIComponent(batchId) + "&sha256=" + encodeURIComponent(sha256) +
            "&sourceId=" + encodeURIComponent(group.id) + "&page=" + encodeURIComponent(targetPage) +
            "&pageSize=" + encodeURIComponent(pageSize);
        try {
            var response = await fetch("/api/radiation/raw?" + query,
                { cache: "no-store", headers: { "X-GIS-Request": "1" } });
            if (response.status === 404) throw new Error("原始记录接口不可用，请关闭软件并更新 Qt 插件后重启");
            var result = await response.json();
            if (!response.ok) throw new Error(result.error || "HTTP " + response.status);
            if (version !== requestVersion || group !== currentGroup) return;
            if (Number(result.sourceId) !== Number(group.id) || !Array.isArray(result.records))
                throw new Error("Qt 后端返回的原始记录不属于当前辐射源组");
            page = result.page;
            totalPages = Math.max(1, Number(result.totalPages) || 1);
            updatePager();
            var start = (page - 1) * pageSize + 1;
            var end = start + result.records.length - 1;
            el("radiationRawSummary").textContent = "本组共 " + Number(result.total).toLocaleString("zh-CN") +
                " 条有效记录 · 第 " + page + " / " + totalPages + " 页 · 当前显示第 " + start + "–" + end + " 条";
            renderTable(result.records);
        } catch (error) {
            if (version !== requestVersion || group !== currentGroup) return;
            el("radiationRawSummary").textContent = "原始记录读取失败";
            el("radiationRawBody").textContent = error.message;
        }
    }

    App.onRadiationRawGroupChanged = function (group) {
        currentGroup = group;
        ++requestVersion;
        page = 1;
        totalPages = 1;
        el("radiationRawTitle").textContent = group ? (group.name || "辐射源 " + group.id) + " · 原始信息" : "辐射源原始信息";
        updatePager();
        if (group && !el("radiationRawPanel").hidden) loadPage(1);
        if (!group) App.toggleRadiationRawPanel(false);
    };

    App.toggleRadiationRawPanel = function (force) {
        var panel = el("radiationRawPanel");
        var open = typeof force === "boolean" ? force : panel.hidden;
        if (open && !currentGroup) return;
        panel.hidden = !open;
        var toggle = el("radiationRawToggle");
        toggle.setAttribute("aria-expanded", String(open));
        toggle.textContent = open ? "关闭原始信息" : "查看原始信息";
        if (open) loadPage(page);
        else ++requestVersion;
    };

    el("radiationRawApplySize").addEventListener("click", function () {
        var requested = Number(el("radiationRawPageSize").value);
        if (!Number.isInteger(requested) || requested < 1 || requested > 200) {
            el("radiationRawSummary").textContent = "每页最多可设置 1–200 条记录。";
            return;
        }
        pageSize = requested;
        page = 1;
        loadPage(1);
    });
    el("radiationRawFirst").addEventListener("click", function () { loadPage(1); });
    el("radiationRawPrev").addEventListener("click", function () { loadPage(page - 1); });
    el("radiationRawNext").addEventListener("click", function () { loadPage(page + 1); });
    el("radiationRawLast").addEventListener("click", function () { loadPage(totalPages); });
    el("radiationRawGo").addEventListener("click", function () {
        var target = Number(el("radiationRawPageInput").value);
        if (!Number.isInteger(target) || target < 1 || target > totalPages) {
            el("radiationRawSummary").textContent = "请输入 1–" + totalPages + " 之间的页码。";
            return;
        }
        loadPage(target);
    });
    el("radiationRawPageInput").addEventListener("keydown", function (event) {
        if (event.key === "Enter") el("radiationRawGo").click();
    });
})();
