var App = window.App || {};

(function () {
    'use strict';

    var MAX_CANDIDATES = 5;

    function byId(id) {
        return document.getElementById(id);
    }

    function escapeHtml(text) {
        return String(text == null ? '' : text)
            .replace(/&/g, '&amp;')
            .replace(/</g, '&lt;')
            .replace(/>/g, '&gt;')
            .replace(/"/g, '&quot;')
            .replace(/'/g, '&#39;');
    }

    function appendMessage(role, text) {
        var body = byId('aiChatMessages');
        if (!body) return;
        var item = document.createElement('div');
        item.className = 'ai-msg ai-msg-' + role;
        item.innerHTML = '<div class="ai-msg-bubble">' + escapeHtml(text).replace(/\n/g, '<br>') + '</div>';
        body.appendChild(item);
        body.scrollTop = body.scrollHeight;
    }

    function setBusy(busy) {
        var send = byId('aiChatSend');
        var input = byId('aiChatInput');
        if (send) send.disabled = !!busy;
        if (input) input.disabled = !!busy;
        if (send) send.textContent = busy ? '解析中' : '发送';
    }

    function normalizeText(text) {
        return String(text || '').trim().toUpperCase();
    }

    function targetName(target, fallbackId) {
        return (target && (target.alias || target.name || target.internationalDesignator || target.cosparId)) || ('NORAD-' + fallbackId);
    }

    function extractNumericId(value) {
        var match = String(value || '').match(/\d{3,8}/);
        return match ? parseInt(match[0], 10) : NaN;
    }

    function satIdExists(id) {
        return App._satData && App._satData[id] ? true : false;
    }

    App.findSatelliteCandidates = function (query, noradId) {
        var data = App._satData || {};
        if (!Object.keys(data).length) return [];

        var directId = extractNumericId(noradId || query);
        if (!isNaN(directId) && data[directId]) {
            return [{ id: directId, score: 0, target: data[directId]._targetData || {} }];
        }

        var q = normalizeText(query);
        if (!q) return [];

        var results = [];
        Object.keys(data).forEach(function (id) {
            var sd = data[id];
            var td = (sd && sd._targetData) || {};
            var fields = [td.alias, td.name, td.constellation, td.type, td.missionPurpose, td.noradId, td.id, td.internationalDesignator, td.cosparId, td.cosparPart];
            var best = -1;
            for (var i = 0; i < fields.length; i++) {
                var value = normalizeText(fields[i]);
                if (!value) continue;
                if (value === q) { best = 0; break; }
                if (value.indexOf(q) !== -1) best = best < 0 ? 1 : Math.min(best, 1);
            }
            if (best >= 0) results.push({ id: parseInt(id, 10), score: best, target: td });
        });

        results.sort(function (a, b) {
            if (a.score !== b.score) return a.score - b.score;
            return a.id - b.id;
        });
        return results.slice(0, MAX_CANDIDATES);
    };

    function flyToLocation(args) {
        if (!App.viewer || !App.viewer.camera || !window.Cesium) {
            return '地球视图尚未就绪';
        }
        var lng = parseFloat(args.lng);
        var lat = parseFloat(args.lat);
        var alt = parseFloat(args.alt || 500000);
        if (isNaN(lng) || isNaN(lat) || lng < -180 || lng > 180 || lat < -90 || lat > 90) {
            return '坐标无效，无法跳转';
        }
        alt = Math.max(1000, Math.min(alt, 50000000));
        App.viewer.camera.flyTo({
            destination: Cesium.Cartesian3.fromDegrees(lng, lat, alt),
            orientation: { heading: 0, pitch: Cesium.Math.toRadians(-60), roll: 0 },
            duration: 1.6
        });
        return '已跳转到' + (args.name ? ' ' + args.name : '指定位置');
    }

    function followSatellite(args) {
        if (!App._satData || Object.keys(App._satData).length === 0) {
            return '当前还没有卫星数据，请先点击“获取实时数据”';
        }

        var candidates = App.findSatelliteCandidates(args.query, args.noradId);
        if (candidates.length === 0) {
            return '未找到匹配卫星，请尝试输入更精确的名称或 NORAD ID';
        }
        if (candidates.length > 1 && !args.noradId) {
            return '找到多个候选：' + candidates.map(function (c) {
                return targetName(c.target, c.id) + ' / ' + c.id;
            }).join('，') + '。请指定 NORAD ID。';
        }

        var id = candidates[0].id;
        if (!satIdExists(id)) return '卫星数据不存在：' + id;
        if (typeof App.selectSatelliteOnGlobe !== 'function') return '卫星跟随模块尚未就绪';
        App.selectSatelliteOnGlobe(id);
        return '正在跟随 ' + targetName(candidates[0].target, id) + ' / ' + id;
    }

    function formatPassTime(unixSeconds) {
        if (!unixSeconds) return '--';
        return new Date(unixSeconds * 1000).toLocaleString('zh-CN', { hour12: false });
    }

    function predictSatellitePasses(args) {
        if (!App._satData || Object.keys(App._satData).length === 0) {
            return Promise.resolve('当前还没有 KeepTrack 卫星数据，请先点击“获取实时数据”');
        }
        if (typeof App.predictSatellitePasses !== 'function') {
            return Promise.resolve('卫星过境预测模块尚未就绪');
        }

        var lat = Number(args.lat);
        var lng = Number(args.lng);
        if (!isFinite(lat) || !isFinite(lng)) return Promise.resolve('预测地点坐标无效');

        var durationHours = Number(args.durationHours || 3);
        var radiusKm = Number(args.radiusKm || 300);
        var locationName = args.locationName || args.name || '指定地点';

        return App.predictSatellitePasses(args).then(function (prediction) {
            var passes = prediction.passes || [];
            if (passes.length === 0) {
                return '未来' + durationHours + '小时内，未发现途经' + locationName + '周边' + radiusKm + '公里的卫星。';
            }

            var lines = [
                '未来' + durationHours + '小时内途经' + locationName + '周边' + radiusKm + '公里的卫星共 ' + passes.length + ' 颗：'
            ];
            for (var i = 0; i < passes.length; i++) {
                var pass = passes[i];
                var sd = App._satData[pass.id];
                var td = (sd && sd._targetData) || {};
                lines.push(
                    (i + 1) + '. 名称：' + targetName(td, pass.id)
                    + '；ID：' + pass.id
                    + '；国家：' + (td.country || td.missionOwner || '未知')
                    + '；类型：' + (td.type || td.missionPurpose || '未知')
                    + '；最近时刻：' + formatPassTime(pass.closestUnixSeconds)
                    + '；最近距离：' + Number(pass.distanceKm || 0).toFixed(1) + ' km'
                );
            }
            return lines.join('\n');
        }).catch(function (err) {
            return '卫星过境预测失败：' + err.message;
        });
    }

    App.executeAiCommand = function (command) {
        if (!command || !command.action) return 'AI 未返回可执行命令';
        var args = command.args || {};
        switch (command.action) {
            case 'flyToLocation':
                return flyToLocation(args);
            case 'followSatellite':
                return followSatellite(args);
            case 'predictSatellitePasses':
                return predictSatellitePasses(args);
            case 'cancelFollow':
                if (typeof App.untrackAndResetCamera === 'function') {
                    App.untrackAndResetCamera();
                    return '已取消卫星跟随';
                }
                return '取消跟随模块尚未就绪';
            case 'explain':
                return command.reply || '我还不能执行这个请求';
            default:
                return '不支持的 AI 命令：' + command.action;
        }
    };

    App.sendAiChat = function () {
        var input = byId('aiChatInput');
        if (!input) return;
        var text = input.value.trim();
        if (!text) return;
        input.value = '';
        appendMessage('user', text);
        setBusy(true);

        fetch('/api/ai/chat', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ message: text })
        })
            .then(function (r) {
                return r.json().catch(function () { return {}; }).then(function (body) {
                    return { ok: r.ok, status: r.status, body: body };
                });
            })
            .then(function (res) {
                if (!res.ok) throw new Error(res.body.error || ('HTTP ' + res.status));
                var reply = res.body.reply || '已收到 AI 响应';
                appendMessage('assistant', reply);
                var command = res.body.command || (Array.isArray(res.body.commands) ? res.body.commands[0] : null);
                return Promise.resolve(App.executeAiCommand(command)).then(function (result) {
                    if (result && result !== reply) appendMessage('system', result);
                    if (typeof App.showToast === 'function') App.showToast(result || reply, 'success');
                });
            })
            .catch(function (err) {
                appendMessage('system', 'AI 请求失败：' + err.message);
                if (typeof App.showToast === 'function') App.showToast('AI 请求失败：' + err.message, 'error');
            })
            .finally(function () {
                setBusy(false);
                if (input) input.focus();
            });
    };

    App.toggleAiChat = function () {
        var panel = byId('aiChatPanel');
        if (!panel) return;
        panel.classList.toggle('open');
        if (panel.classList.contains('open')) {
            var input = byId('aiChatInput');
            if (input) setTimeout(function () { input.focus(); }, 120);
        }
    };

    function install() {
        var input = byId('aiChatInput');
        var send = byId('aiChatSend');
        if (send) send.addEventListener('click', App.sendAiChat);
        if (input) {
            input.addEventListener('keydown', function (e) {
                if (e.key === 'Enter' && !e.shiftKey) {
                    e.preventDefault();
                    App.sendAiChat();
                }
            });
        }
    }

    if (document.readyState === 'loading') {
        document.addEventListener('DOMContentLoaded', install);
    } else {
        install();
    }
})();