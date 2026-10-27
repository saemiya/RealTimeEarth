/* 卫星态势页面：负责导航、目录和卡片状态；卫星数据与地图动作沿用现有 App 模块。 */
var App = window.App || {};

(function () {
    'use strict';

    var listTimer = null;
    // 后端一次可推送数万颗卫星；目录只创建前 80 个节点，匹配数量仍按全量数据统计。
    var maxVisibleRows = 80;
    var cachedTypeCount = -1;
    var satelliteRailOpen = true;
    var infoPanelOpen = true;

    function byId(id) { return document.getElementById(id); }

    function setText(id, value) {
        var el = byId(id);
        if (el) el.textContent = value;
    }

    // 总览、目标详情和 AI 对话共用右侧区域，按当前目标和对话状态互斥显示。
    function updateOverviewVisibility() {
        var overview = byId('overviewPanel');
        var detail = byId('detailPanel');
        var chat = byId('aiChatPanel');
        var chatOpen = !!(chat && chat.classList.contains('open'));
        var infoVisible = infoPanelOpen && !chatOpen;
        if (overview) overview.style.display = App.selectedTargetId == null && infoVisible ? 'flex' : 'none';
        if (detail) detail.style.display = App.selectedTargetId != null && infoVisible ? 'block' : 'none';
        var infoButton = byId('btnToggleInfoPanel');
        if (infoButton) {
            infoButton.classList.toggle('active', infoVisible);
            infoButton.setAttribute('aria-expanded', String(infoVisible));
            infoButton.title = infoVisible ? '隐藏卫星信息面板' : '显示卫星信息面板';
        }
        var rows = document.querySelectorAll('.sat-target-row');
        for (var i = 0; i < rows.length; i++) {
            rows[i].classList.toggle('selected', rows[i].dataset.targetId === String(App.selectedTargetId));
        }
    }

    // 关闭只隐藏浮层，不清空目录、筛选条件或当前跟踪目标。
    App.missionToggleSatelliteRail = function (force) {
        satelliteRailOpen = typeof force === 'boolean' ? force : !satelliteRailOpen;
        var rail = byId('satControlRail');
        if (rail) rail.style.display = satelliteRailOpen ? 'flex' : 'none';
        var button = byId('btnToggleSatelliteRail');
        if (button) {
            button.classList.toggle('active', satelliteRailOpen);
            button.setAttribute('aria-expanded', String(satelliteRailOpen));
            button.title = satelliteRailOpen ? '隐藏关注目标 · 卫星' : '显示关注目标 · 卫星';
        }
        return satelliteRailOpen;
    };

    App.missionToggleInfoPanel = function (force) {
        var chat = byId('aiChatPanel');
        var chatOpen = !!(chat && chat.classList.contains('open'));
        var currentlyVisible = infoPanelOpen && !chatOpen;
        infoPanelOpen = typeof force === 'boolean' ? force : !currentlyVisible;
        if (infoPanelOpen && chatOpen && typeof App.toggleAiChat === 'function') App.toggleAiChat();
        updateOverviewVisibility();
        return infoPanelOpen;
    };

    App.missionSetListTab = function (tab) {
        var panelId = { targets: 'satelliteListPanel', types: 'satTypeListPanel', constellations: 'constellationPanel' }[tab];
        if (!panelId) return;
        App.missionToggleSatelliteRail(true);
        var buttons = document.querySelectorAll('.rail-tabs button');
        for (var i = 0; i < buttons.length; i++) buttons[i].classList.toggle('active', buttons[i].dataset.listTab === tab);
        var panels = document.querySelectorAll('#satControlRail .rail-tab-panel');
        for (var j = 0; j < panels.length; j++) panels[j].classList.toggle('active', panels[j].id === panelId);
        if (tab === 'targets') scheduleListRender(0);
    };

    App.missionSetWorkspace = function (workspace) {
        var buttons = document.querySelectorAll('.mission-nav button');
        for (var i = 0; i < buttons.length; i++) buttons[i].classList.toggle('active', buttons[i].dataset.workspace === workspace);
        if (workspace === 'overview') {
            var overviewChat = byId('aiChatPanel');
            if (overviewChat && overviewChat.classList.contains('open') && typeof App.toggleAiChat === 'function') App.toggleAiChat();
            App.missionSetListTab('targets');
            if (App.selectedTargetId != null && typeof App.closeDetail === 'function') App.closeDetail();
        } else if (workspace === 'assistant') {
            var chat = byId('aiChatPanel');
            if (chat && !chat.classList.contains('open') && typeof App.toggleAiChat === 'function') App.toggleAiChat();
        } else if (workspace === 'situation') {
            var activeChat = byId('aiChatPanel');
            if (activeChat && activeChat.classList.contains('open') && typeof App.toggleAiChat === 'function') App.toggleAiChat();
        }
    };

    // 批量卫星数据到达时合并多次刷新，避免每个批次都重建目录 DOM。
    function scheduleListRender(delay) {
        if (listTimer) clearTimeout(listTimer);
        listTimer = setTimeout(function () { listTimer = null; renderSatelliteList(); }, delay == null ? 650 : delay);
    }

    function satelliteType(sd) {
        var t = sd && sd._targetData || {};
        return String((sd && sd._satType) || t.type || t.missionPurpose || '其他');
    }

    function satelliteName(id, sd) {
        var t = sd && sd._targetData || {};
        return String(t.alias || t.name || t.objectName || ('NORAD-' + id));
    }

    // 类型选项只在卫星总数变化时重算；保留用户当前选择。
    function updateTypeFilter(ids, data) {
        if (ids.length === cachedTypeCount) return;
        cachedTypeCount = ids.length;
        var select = byId('satListType');
        if (!select) return;
        var previous = select.value;
        var counts = {};
        for (var i = 0; i < ids.length; i++) {
            var type = satelliteType(data[ids[i]]);
            counts[type] = (counts[type] || 0) + 1;
        }
        var types = Object.keys(counts).sort(function (a, b) { return counts[b] - counts[a]; }).slice(0, 30);
        select.textContent = '';
        var all = document.createElement('option');
        all.value = ''; all.textContent = '全部'; select.appendChild(all);
        for (var j = 0; j < types.length; j++) {
            var option = document.createElement('option');
            option.value = types[j]; option.textContent = types[j]; select.appendChild(option);
        }
        select.value = previous;
        if (select.value !== previous) select.value = '';
    }

    // 先在全量缓存中筛选，再截取可见行；不改变地图上的目标数据。
    function renderSatelliteList() {
        var body = byId('satelliteListBody');
        if (!body) return;
        var data = App._satData || {};
        var ids = Object.keys(data);
        var query = String((byId('satListSearch') && byId('satListSearch').value) || '').trim().toLowerCase();
        var typeFilter = (byId('satListType') && byId('satListType').value) || '';
        updateTypeFilter(ids, data);

        var fragment = document.createDocumentFragment();
        var matches = 0;
        for (var i = 0; i < ids.length; i++) {
            var id = ids[i];
            var sd = data[id];
            var type = satelliteType(sd);
            if (typeFilter && type !== typeFilter) continue;
            var name = satelliteName(id, sd);
            if (query && (name + ' ' + id + ' ' + type).toLowerCase().indexOf(query) < 0) continue;
            matches++;
            if (matches > maxVisibleRows) continue;

            var row = document.createElement('button');
            row.type = 'button'; row.className = 'sat-target-row'; row.dataset.targetId = id;
            row.title = name + ' · NORAD ' + id;
            var marker = document.createElement('span');
            marker.className = 'sat-target-indicator'; marker.textContent = '▲';
            var label = document.createElement('span');
            label.className = 'sat-target-name'; label.textContent = name;
            var code = document.createElement('span');
            code.className = 'sat-target-id'; code.textContent = id;
            row.appendChild(marker); row.appendChild(label); row.appendChild(code);
            fragment.appendChild(row);
        }
        body.textContent = '';
        if (matches) body.appendChild(fragment);
        else {
            var empty = document.createElement('div');
            empty.className = 'sat-list-empty';
            empty.textContent = ids.length ? '没有匹配的卫星目标' : '暂无卫星数据 · 导入 OMM 或获取实时数据';
            body.appendChild(empty);
        }

        setText('satListCount', String(ids.length));
        setText('satListShown', matches > maxVisibleRows ? matches + ' 条 · 显示前 ' + maxVisibleRows : matches + ' 条');
        setText('satListFooter', ids.length ? '已接入 ' + ids.length + ' 个卫星目标' : '等待数据接入');
        setText('ovTotal', String(ids.length));
        setText('ovActive', (byId('scbActive') && byId('scbActive').textContent) || '0');
        updateOverviewVisibility();
    }

    // 时间轴固定显示 UTC+8，避免运行主机的本地时区影响页面标注。
    function formatShanghai(date) {
        return new Date(date.getTime() + 8 * 3600000).toISOString().slice(0, 19).replace('T', ' ');
    }

    function tickClock() {
        var now = new Date();
        setText('missionClock', formatShanghai(now));
        setText('timelineStart', formatShanghai(new Date(now.getTime() - 2 * 3600000)).slice(11, 16));
        setText('timelineMiddle', formatShanghai(new Date(now.getTime() - 3600000)).slice(11, 16));
        setText('timelineEnd', formatShanghai(now).slice(11, 16));
    }

    function install() {
        var list = byId('satelliteListBody');
        if (list) list.addEventListener('click', function (event) {
            var row = event.target.closest('.sat-target-row');
            if (!row) return;
            var id = parseInt(row.dataset.targetId, 10);
            if (!isNaN(id) && typeof App.selectSatelliteOnGlobe === 'function') App.selectSatelliteOnGlobe(id);
        });

        var search = byId('satListSearch');
        if (search) search.addEventListener('input', function () { scheduleListRender(160); });
        var globalSearch = byId('missionGlobalSearch');
        if (globalSearch) {
            globalSearch.addEventListener('input', function () {
                if (search) search.value = globalSearch.value;
                App.missionSetListTab('targets');
                scheduleListRender(160);
            });
            globalSearch.addEventListener('keydown', function (event) {
                if (event.key !== 'Enter') return;
                var first = list && list.querySelector('.sat-target-row');
                if (first && typeof App.selectSatelliteOnGlobe === 'function') App.selectSatelliteOnGlobe(parseInt(first.dataset.targetId, 10));
            });
        }
        var filter = byId('satListType');
        if (filter) filter.addEventListener('change', function () { scheduleListRender(0); });

        // 复用旧模块的数据处理和相机动作，只在其完成后同步新界面状态。
        if (typeof App.handleTargetData === 'function') {
            var originalHandleTargets = App.handleTargetData;
            App.handleTargetData = function () {
                var result = originalHandleTargets.apply(this, arguments);
                scheduleListRender(700);
                return result;
            };
        }
        if (typeof App.showDetail === 'function') {
            var originalShowDetail = App.showDetail;
            App.showDetail = function () {
                var result = originalShowDetail.apply(this, arguments);
                updateOverviewVisibility();
                return result;
            };
        }
        if (typeof App.closeDetail === 'function') {
            var originalCloseDetail = App.closeDetail;
            App.closeDetail = function () {
                var result = originalCloseDetail.apply(this, arguments);
                updateOverviewVisibility();
                return result;
            };
        }
        if (typeof App.untrackAndResetCamera === 'function') {
            var originalUntrack = App.untrackAndResetCamera;
            App.untrackAndResetCamera = function () {
                var result = originalUntrack.apply(this, arguments);
                var detail = byId('detailPanel');
                if (detail) detail.style.display = 'none';
                updateOverviewVisibility();
                return result;
            };
        }
        if (typeof App.toggleMapMode === 'function') {
            var originalToggleMode = App.toggleMapMode;
            App.toggleMapMode = function () {
                var result = originalToggleMode.apply(this, arguments);
                setText('missionMapMode', App.OFFLINE_MODE ? '离线影像' : '在线影像');
                return result;
            };
        }
        if (typeof App.toggleAiChat === 'function') {
            var originalToggleChat = App.toggleAiChat;
            App.toggleAiChat = function () {
                var result = originalToggleChat.apply(this, arguments);
                updateOverviewVisibility();
                return result;
            };
        }

        tickClock();
        setInterval(tickClock, 1000);
        App.missionToggleSatelliteRail(true);
        renderSatelliteList();
        setText('ovConnection', App.wsConnected ? '已连接' : '连接中');
    }

    App.onMissionConnectionChange = function (connected) {
        setText('ovConnection', connected ? '已连接' : '重连中');
    };

    if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', install);
    else install();
})();
