/* 本地 RadiationSourceDesc 文件导入：348 字节定长、大端字段、分块统计并限量取样。 */
var App = window.App || {};

(function () {
    "use strict";
    var RECORD_SIZE = 348;
    var RECORDS_PER_CHUNK = 16384;
    var SAMPLES_PER_SOURCE = 3000;
    var importVersion = 0;
    var categoryNames = { aircraft: "飞机", ship: "舰船", vessel: "舰船",
        uav: "无人机", usv: "无人水面艇", helicopter: "直升机",
        satellite: "卫星", ground_radar: "地面雷达" };

    function element(id) { return document.getElementById(id); }
    function formatCount(value) { return value.toLocaleString("zh-CN"); }
    function status(message) { element("radiationReadStatus").textContent = message; }
    function categoryName(value) { return categoryNames[value] || value || "未知类型"; }

    function readChunk(file, start, end) {
        // FileReader 兼容桌面端所用的 Qt WebEngine；每次只保留约 5.7 MB 缓冲。
        return new Promise(function (resolve, reject) {
            var reader = new FileReader();
            reader.onload = function () { resolve(reader.result); };
            reader.onerror = function () { reject(reader.error || new Error("文件读取失败")); };
            reader.readAsArrayBuffer(file.slice(start, end));
        });
    }

    function firstMetrics(view, offset) {
        return {
            rfMHz: view.getUint32(offset + 36, false) / 10,
            pwNs: view.getUint32(offset + 228, false),
            priNs: view.getUint32(offset + 84, false),
            priUs: view.getUint32(offset + 84, false) / 1000,
            doaAz: view.getInt16(offset + 280, false) / 10,
            doaEl: view.getInt16(offset + 282, false) / 10
        };
    }

    async function classify(file, version) {
        if (!file.size || file.size % RECORD_SIZE !== 0) {
            throw new Error("文件长度不是 348 字节记录的整数倍，请选择 RadiationSourceDesc 原始二进制文件");
        }
        var groups = new Map();
        var invalid = 0;
        var total = file.size / RECORD_SIZE;
        var chunkBytes = RECORD_SIZE * RECORDS_PER_CHUNK;
        var progress = element("radiationReadProgress");
        for (var start = 0; start < file.size; start += chunkBytes) {
            if (version !== importVersion) return null;
            var end = Math.min(file.size, start + chunkBytes);
            var view = new DataView(await readChunk(file, start, end));
            for (var offset = 0; offset < view.byteLength; offset += RECORD_SIZE) {
                if (view.getUint16(offset, false) !== 0x55aa ||
                    view.getUint16(offset + 346, false) !== 0xaa55) {
                    ++invalid;
                    continue;
                }
                var id = view.getUint16(offset + 2, false);
                if (!id) { ++invalid; continue; }
                var group = groups.get(id);
                if (!group) {
                    if (groups.size >= 64) { ++invalid; continue; }
                    group = {
                        id: id, count: 0, located: 0, samples: [],
                        matchObservations: [], firstToa: 0, lastToa: 0,
                        metrics: firstMetrics(view, offset)
                    };
                    groups.set(id, group);
                }
                ++group.count;
                var timestamp = view.getUint32(offset + 8, false);
                if (group.count === 1) group.firstToa = timestamp;
                group.lastToa = view.getUint32(offset + 12, false);
                // 留下每组最早与最新的少量观测值供数据库匹配，不上传原始二进制文件。
                var observations = group.matchObservations;
                if (group.count <= 2) observations.push(firstMetrics(view, offset));
                else if (observations.length < 4) observations.push(firstMetrics(view, offset));
                else {
                    observations[2] = observations[3];
                    observations[3] = firstMetrics(view, offset);
                }
                if (view.getUint8(offset + 284) !== 1) continue;
                var lon = view.getInt32(offset + 288, false) / 1e6;
                var lat = view.getInt32(offset + 292, false) / 1e6;
                if (lon < -180 || lon > 180 || lat < -90 || lat > 90) continue;
                ++group.located;
                // Reservoir sampling 保证整份文件的每组点均有机会出现在地球上。
                var slot = group.samples.length < SAMPLES_PER_SOURCE
                    ? group.samples.length : Math.floor(Math.random() * group.located);
                if (slot < SAMPLES_PER_SOURCE) {
                    var sample = {
                        lon: lon, lat: lat,
                        altitude: view.getUint32(offset + 296, false),
                        observation: view.getUint32(offset + 4, false),
                        // RadiationSourceDesc has no pulse-level TOA; firstInterceptTime is the arrival-time field.
                        toa: view.getUint32(offset + 8, false)
                    };
                    if (slot === group.samples.length) group.samples.push(sample);
                    else group.samples[slot] = sample;
                }
            }
            progress.value = Math.round(end / file.size * 100);
            status("读取中 " + progress.value + "% · 已扫描 " + formatCount(end / RECORD_SIZE) +
                " / " + formatCount(total) + " 条记录");
        }
        if (!groups.size) throw new Error("未发现有效的 RadiationSourceDesc 记录");
        var list = Array.from(groups.values()).sort(function (a, b) { return a.id - b.id; });
        var sampleLimit = Math.max(1, Math.floor(48000 / list.length));
        list.forEach(function (group) { group.samples.length = Math.min(group.samples.length, sampleLimit); });
        return { groups: list, total: total, invalid: invalid };
    }

    // 将各组的有限观测值送到本地后端；返回值只保存候选类型与图片编号。
    App.classifyRadiationGroups = async function (groups) {
        var payload = groups.map(function (group) {
            var observations = group.matchObservations;
            if (!observations || !observations.length) observations = group.metrics ? [group.metrics] : [];
            return {
                id: group.id,
                observations: observations.map(function (item) {
                    return {
                        rfMHz: item.rfMHz,
                        pwNs: item.pwNs,
                        priNs: item.priNs === undefined ? Math.round(item.priUs * 1000) : item.priNs,
                        doaAz: item.doaAz,
                        doaEl: item.doaEl
                    };
                })
            };
        });
        try {
            var response = await fetch("/api/radiation/classify", {
                method: "POST", headers: { "Content-Type": "application/json" },
                body: JSON.stringify({ groups: payload }), cache: "no-store"
            });
            var data = await response.json();
            if (!response.ok) throw new Error(data.error || "HTTP " + response.status);
            if (!Array.isArray(data.groups) || data.groups.length !== groups.length)
                throw new Error("数据库返回的分组数量不正确");
            var byId = new Map(data.groups.map(function (result) { return [Number(result.id), result]; }));
            var matched = 0;
            groups.forEach(function (group) {
                if (!byId.has(group.id)) throw new Error("数据库返回的分组编号不完整");
                group.classification = byId.get(group.id);
                group.matchedType = group.classification.matched ?
                    categoryName(group.classification.deviceCategory) : null;
                group.classificationStatus = group.classification.matched ? "matched" : "unmatched";
                if (group.classification.matched) ++matched;
            });
            return { matched: matched, error: "" };
        } catch (error) {
            groups.forEach(function (group) {
                group.classification = null;
                group.matchedType = null;
                group.classificationStatus = "error";
            });
            return { matched: 0, error: error.message };
        }
    };

    // 在详情面板中显示分类结果和选中组的原始观测摘要。
    function showRadiationDetail(group) {
        var panel = element("radiationDetailPanel");
        if (!group) { panel.hidden = true; return; }
        panel.hidden = false;
        element("radiationDetailTitle").textContent = group.name || "辐射源 " + group.id;
        var match = group.classification;
        element("radiationDetailType").textContent = match && match.matched ?
            match.deviceNameZh + " · " + group.matchedType : "设备类型未确定";
        var badge = element("radiationDetailBadge");
        badge.classList.toggle("verified", Boolean(match && match.verified));
        badge.textContent = match && match.matched ?
            (match.verified ? "已核实特征" : "模拟特征候选 · 需人工核实") :
            group.classificationStatus === "error" ? "数据库比对不可用" : "数据库未匹配";
        var image = element("radiationDetailImage");
        var empty = element("radiationDetailImageEmpty");
        image.onload = null;
        image.onerror = null;
        image.removeAttribute("src");
        image.hidden = true;
        empty.hidden = false;
        empty.textContent = match && match.matched ? "正在读取数据库图片…" : "暂无匹配图片";
        if (match && match.matched && Number.isInteger(match.imageId)) {
            image.onload = function () { image.hidden = false; empty.hidden = true; };
            image.onerror = function () { image.hidden = true; empty.hidden = false; empty.textContent = "数据库图片读取失败"; };
            image.src = "/api/radiation/image?id=" + encodeURIComponent(match.imageId);
        }

        var fields = element("radiationDetailFields");
        fields.textContent = "";
        function addField(label, value) {
            var key = document.createElement("dt"), content = document.createElement("dd");
            key.textContent = label;
            content.textContent = String(value);
            fields.appendChild(key);
            fields.appendChild(content);
        }
        addField("辐射源编号", group.id);
        addField("记录数量", formatCount(group.count));
        addField("有效定位", formatCount(group.located === undefined ? group.count : group.located));
        var location = group.centerLon !== undefined && group.centerLat !== undefined ?
            { lon: Number(group.centerLon), lat: Number(group.centerLat) } :
            group.samples && group.samples.length ? group.samples[0] : null;
        if (location && Number.isFinite(location.lon) && Number.isFinite(location.lat))
            addField(group.centerLon === undefined ? "采样位置" : "轨迹中心",
                location.lon.toFixed(4) + "° / " + location.lat.toFixed(4) + "°");
        if (group.metrics) {
            addField("RF", group.metrics.rfMHz + " MHz");
            addField("PW", group.metrics.pwNs + " ns");
            addField("PRI", group.metrics.priUs + " μs");
            addField("DOA", group.metrics.doaAz + "° / " + group.metrics.doaEl + "°");
        }
        if (group.firstToa) addField("首次截获", new Date(group.firstToa * 1000).toLocaleString("zh-CN"));
        if (group.lastToa) addField("最新截获", new Date(group.lastToa * 1000).toLocaleString("zh-CN"));
        if (match && match.matched) {
            addField("比对记录", match.matchedObservations + " / " + match.testedObservations);
            addField("候选排序分", Number(match.rankingScore).toFixed(1) + "（非置信度）");
            addField("特征来源", match.featureOrigin);
        }
    }

    // 允许用户关闭右侧图片与参数卡片，地图选中状态保持不变。
    App.closeRadiationDetail = function () { element("radiationDetailPanel").hidden = true; };

    function renderGroups(groups) {
        var container = element("radiationSourceGroups");
        // Qt WebEngine 的旧内核可能没有 replaceChildren/append，使用基础 DOM API。
        container.textContent = "";
        groups.forEach(function (group) {
            // Selection and visibility are separate controls so switching a group does not redraw its TOA path.
            var row = document.createElement("div");
            row.className = "radiation-group-row";
            row.setAttribute("data-source-id", String(group.id));
            var select = document.createElement("button");
            select.type = "button";
            select.className = "radiation-group-select";
            select.setAttribute("aria-pressed", "false");
            select.setAttribute("aria-label", "定位并按到达时间高亮辐射源 " + group.id);
            select.title = "定位到辐射源上方 200 km 并显示轨迹";
            select.addEventListener("click", function () { App.selectRadiationSource(group.id); });
            var switchLabel = document.createElement("label");
            switchLabel.className = "radiation-group-switch";
            switchLabel.title = "显示或隐藏辐射源 " + group.id;
            var check = document.createElement("input");
            check.type = "checkbox";
            check.value = String(group.id);
            check.checked = true;
            check.setAttribute("role", "switch");
            check.setAttribute("aria-label", "显示辐射源 " + group.id);
            check.addEventListener("change", function () {
                App.setRadiationSourceVisible(group.id, check.checked);
            });
            var track = document.createElement("span");
            track.className = "radiation-group-switch-track";
            track.setAttribute("aria-hidden", "true");
            switchLabel.appendChild(check);
            switchLabel.appendChild(track);
            var dot = document.createElement("i");
            dot.className = "radiation-group-dot";
            dot.style.backgroundColor = App.radiationSourceColor(group.id);
            var copy = document.createElement("span");
            copy.className = "radiation-group-copy";
            var title = document.createElement("span");
            title.className = "radiation-group-title";
            var name = document.createElement("strong");
            name.textContent = group.name || "辐射源 " + (group.id < 10 ? "0" : "") + group.id;
            var count = document.createElement("span");
            count.textContent = formatCount(group.count) + " 条";
            title.appendChild(name);
            title.appendChild(count);
            var metrics = document.createElement("small");
            metrics.className = "radiation-group-metrics";
            metrics.textContent = group.metrics ?
                (group.carrierType ? group.carrierType + " · " : "") +
                "RF " + group.metrics.rfMHz + " MHz · PW " + group.metrics.pwNs +
                " ns · PRI " + group.metrics.priUs + " μs · DOA " + group.metrics.doaAz +
                "°/" + group.metrics.doaEl + "° · 定位 " +
                formatCount(group.located === undefined ? group.count : group.located) :
                "项目样例 · 可独立控制地图点位";
            var classification = document.createElement("small");
            classification.className = "radiation-group-classification";
            classification.classList.toggle("unmatched", group.classificationStatus !== "matched");
            classification.textContent = group.classificationStatus === "matched" ?
                "数据库候选：" + group.classification.deviceNameZh + "（" + group.matchedType + "）" :
                group.classificationStatus === "error" ? "数据库比对不可用" : "数据库未匹配";
            copy.appendChild(title);
            copy.appendChild(metrics);
            copy.appendChild(classification);
            select.appendChild(dot);
            select.appendChild(copy);
            row.appendChild(select);
            row.appendChild(switchLabel);
            container.appendChild(row);
        });
        var state = App.getRadiationLayerState();
        App.onRadiationVisibilityChanged(state.active, state.visibility);
        App.onRadiationSelectionChanged(state.selectedSourceId);
    }

    App.onRadiationSelectionChanged = function (selectedId) {
        var container = element("radiationSourceGroups");
        var rows = container.querySelectorAll(".radiation-group-row");
        var selectedRow = null;
        for (var i = 0; i < rows.length; ++i) {
            var chosen = Number(rows[i].getAttribute("data-source-id")) === selectedId;
            rows[i].classList.toggle("radiation-group-selected", chosen);
            rows[i].querySelector(".radiation-group-select").setAttribute("aria-pressed", String(chosen));
            if (chosen) selectedRow = rows[i];
        }
        if (selectedRow) {
            // 只滚动分组列表，确保从地球点位选中的行出现在面板可视区域。
            var listRect = container.getBoundingClientRect();
            var rowRect = selectedRow.getBoundingClientRect();
            if (rowRect.top < listRect.top) container.scrollTop -= listRect.top - rowRect.top;
            else if (rowRect.bottom > listRect.bottom) container.scrollTop += rowRect.bottom - listRect.bottom;
        }
        var currentGroups = App.currentRadiationGroups || [];
        showRadiationDetail(currentGroups.find(function (group) { return Number(group.id) === selectedId; }));
    };

    App.onRadiationVisibilityChanged = function (active, visibility) {
        var container = element("radiationSourceGroups");
        var checks = container.querySelectorAll('input[type="checkbox"]');
        var selected = 0;
        visibility.forEach(function (show) { if (show) ++selected; });
        for (var i = 0; i < checks.length; ++i) {
            var check = checks[i];
            var chosen = visibility.get(Number(check.value)) !== false;
            check.checked = active && chosen;
            check.parentNode.parentNode.classList.toggle("radiation-group-muted", !active || !chosen);
        }
        var summary = element("radiationVisibilitySummary");
        summary.hidden = !visibility.size;
        var selectedId = App.getRadiationLayerState().selectedSourceId;
        summary.textContent = !active ?
            "全部隐藏 · 再次点击右侧开关可恢复 " + selected + " 组选择" :
            "当前显示 " + selected + " / " + visibility.size + " 组辐射源" +
            (selectedId === null ? "" : " · " + selectedId + " 号 TOA 轨迹");
    };

    App.toggleRadiationReadPanel = function (force) {
        var panel = element("radiationReadPanel");
        var open = typeof force === "boolean" ? force : panel.hidden;
        panel.hidden = !open;
        var button = element("btnReadRadiationData");
        button.classList.toggle("active", open);
        button.setAttribute("aria-expanded", String(open));
    };

    App.importRadiationFile = async function (event) {
        var file = event.target.files && event.target.files[0];
        event.target.value = ""; // 允许再次选择同一个文件。
        if (!file) return;
        App.toggleRadiationReadPanel(true);
        var version = ++importVersion;
        var previousName = element("radiationFileName").textContent;
        var previousSummaryHidden = element("radiationReadSummary").hidden;
        element("radiationFileName").textContent = file.name + " · " +
            (file.size / 1024 / 1024).toFixed(1) + " MB";
        element("radiationReadSummary").hidden = true;
        var progress = element("radiationReadProgress");
        progress.hidden = false;
        progress.value = 0;
        status("正在读取本地文件…");
        try {
            var result = await classify(file, version);
            if (!result || version !== importVersion) return;
            status("文件读取完成，正在与辐射源特征数据库比对…");
            var classification = await App.classifyRadiationGroups(result.groups);
            if (version !== importVersion) return;
            App.currentRadiationGroups = result.groups;
            App.renderLocalRadiationData(result.groups, result.total - result.invalid, file.name);
            renderGroups(result.groups);
            var summary = element("radiationReadSummary");
            summary.hidden = false;
            summary.textContent = result.groups.length + " 组辐射源 · " +
                formatCount(result.total - result.invalid) + " 条有效记录" +
                (result.invalid ? " · " + formatCount(result.invalid) + " 条无效" : "") +
                (classification.error ? " · 数据库不可用" :
                    " · 匹配 " + classification.matched + " / " + result.groups.length + " 组");
            status(classification.error ?
                "已读取文件；数据库比对失败：" + classification.error :
                "读取完成；数据库匹配 " + classification.matched + " / " + result.groups.length +
                " 组。点击分类查看图片、参数与 TOA 轨迹。");
        } catch (error) {
            if (version === importVersion) {
                element("radiationFileName").textContent = previousName;
                element("radiationReadSummary").hidden = previousSummaryHidden;
                status("读取失败：" + error.message + "。当前地图数据未更改。");
            }
        } finally {
            if (version === importVersion) progress.hidden = true;
        }
    };

    App.onServerRadiationRestored = function (meta) {
        ++importVersion;
        App.currentRadiationGroups = meta.sources;
        element("radiationFileName").textContent = "项目样例：" + formatCount(meta.totalRecords) + " 条记录";
        var summary = element("radiationReadSummary");
        summary.hidden = false;
        summary.textContent = meta.sources.length + " 组辐射源 · " +
            formatCount(meta.totalRecords) + " 条模拟记录" +
            (meta.classificationError ? " · 数据库不可用" :
                " · 匹配 " + (meta.classifiedCount || 0) + " / " + meta.sources.length + " 组");
        element("radiationReadProgress").hidden = true;
        renderGroups(meta.sources);
        status(meta.classificationError ? "已加载项目样例；数据库比对失败：" + meta.classificationError :
            "已加载项目样例；数据库匹配 " + (meta.classifiedCount || 0) + " / " +
            meta.sources.length + " 组。点击分类查看图片和参数。");
    };
})();
