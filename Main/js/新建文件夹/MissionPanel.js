/**
 * MissionPanel.js — 左侧任务面板
 *
 * 功能:
 *   - 添加卫星 / 添加车辆 按钮
 *   - 点击后弹出表单，填写参数
 *   - 生成 JSON 指令，通过 JsonParser 执行渲染
 *   - 显示已注册实体列表
 *   - 接收 Qt 后端发来的 JSON 指令
 */

var MissionPanel = (function () {
    'use strict';

    var _counter = { satellite: 0, vehicle: 0 };
    var _panel = null;

    /**
     * @param {Cesium.Viewer}   viewer
     * @param {JsonParser}      jsonParser
     * @param {HTMLElement}     container  - 面板挂载容器
     */
    function MissionPanel(viewer, jsonParser, container) {
        this._viewer     = viewer;
        this._parser     = jsonParser;
        this._container  = container;
        this._formVisible = false;
        this._buildUI();
    }

    MissionPanel.prototype._buildUI = function () {
        var html =
            '<div id="missionPanel" class="mission-panel">' +
                '<div class="mp-header">🎯 任务面板</div>' +
                '<div class="mp-body">' +
                    // 按钮组
                    '<div class="mp-section">' +
                        '<button class="mp-btn mp-btn-sat" id="mpBtnSat">🛰️ 添加卫星</button>' +
                        '<button class="mp-btn mp-btn-veh" id="mpBtnVeh">🚗 添加车辆</button>' +
                        '<button class="mp-btn mp-btn-clear" id="mpBtnClear">🗑️ 清除全部</button>' +
                    '</div>' +

                    // 卫星表单
                    '<div class="mp-form" id="mpFormSat" style="display:none">' +
                        '<div class="mp-form-title">🛰️ 卫星参数</div>' +
                        '<label>ID</label><input id="mpSatId" value="sat-001">' +
                        '<label>名称</label><input id="mpSatName" value="卫星A">' +
                        '<label>经度</label><input id="mpSatLng" value="116.4" type="number" step="any">' +
                        '<label>纬度</label><input id="mpSatLat" value="39.9" type="number" step="any">' +
                        '<label>高度(km)</label><input id="mpSatAlt" value="500" type="number">' +
                        '<label>颜色</label><input id="mpSatColor" value="#ff4444" type="color">' +
                        '<div class="mp-form-btns">' +
                            '<button class="mp-btn mp-btn-ok" id="mpSatOk">✅ 确认添加</button>' +
                            '<button class="mp-btn mp-btn-cancel" id="mpSatCancel">取消</button>' +
                        '</div>' +
                    '</div>' +

                    // 车辆表单
                    '<div class="mp-form" id="mpFormVeh" style="display:none">' +
                        '<div class="mp-form-title">🚗 车辆参数</div>' +
                        '<label>ID</label><input id="mpVehId" value="veh-001">' +
                        '<label>名称</label><input id="mpVehName" value="车辆1">' +
                        '<label>经度</label><input id="mpVehLng" value="116.4" type="number" step="any">' +
                        '<label>纬度</label><input id="mpVehLat" value="39.9" type="number" step="any">' +
                        '<label>高度(m)</label><input id="mpVehAlt" value="0" type="number" step="any">' +
                        '<label>朝向(°)</label><input id="mpVehHeading" value="0" type="number">' +
                        '<label>颜色</label><input id="mpVehColor" value="#4488ff" type="color">' +
                        '<div class="mp-form-btns">' +
                            '<button class="mp-btn mp-btn-ok" id="mpVehOk">✅ 确认添加</button>' +
                            '<button class="mp-btn mp-btn-cancel" id="mpVehCancel">取消</button>' +
                        '</div>' +
                    '</div>' +

                    // 实体列表
                    '<div class="mp-section">' +
                        '<div class="mp-list-title">📋 当前实体</div>' +
                        '<div class="mp-list" id="mpEntityList">' +
                            '<div class="mp-empty">暂无实体</div>' +
                        '</div>' +
                    '</div>' +
                '</div>' +
            '</div>';

        this._container.innerHTML = html;
        _panel = document.getElementById('missionPanel');
        this._bindEvents();
    };

    MissionPanel.prototype._bindEvents = function () {
        var self = this;

        // 切换表单显示
        document.getElementById('mpBtnSat').onclick = function () {
            self._toggleForm('mpFormSat');
        };
        document.getElementById('mpBtnVeh').onclick = function () {
            self._toggleForm('mpFormVeh');
        };

        // 取消按钮
        document.getElementById('mpSatCancel').onclick = function () {
            document.getElementById('mpFormSat').style.display = 'none';
        };
        document.getElementById('mpVehCancel').onclick = function () {
            document.getElementById('mpFormVeh').style.display = 'none';
        };

        // 确认添加卫星
        document.getElementById('mpSatOk').onclick = function () {
            var cmd = {
                action: 'addSatellite',
                data: {
                    id:        document.getElementById('mpSatId').value,
                    name:      document.getElementById('mpSatName').value,
                    longitude: parseFloat(document.getElementById('mpSatLng').value),
                    latitude:  parseFloat(document.getElementById('mpSatLat').value),
                    altitude:  parseFloat(document.getElementById('mpSatAlt').value) * 1000,
                    color:     document.getElementById('mpSatColor').value
                }
            };
            self._parser.execute(cmd);
            document.getElementById('mpFormSat').style.display = 'none';
            self._refreshList();
        };

        // 确认添加车辆
        document.getElementById('mpVehOk').onclick = function () {
            var cmd = {
                action: 'addVehicle',
                data: {
                    id:        document.getElementById('mpVehId').value,
                    name:      document.getElementById('mpVehName').value,
                    longitude: parseFloat(document.getElementById('mpVehLng').value),
                    latitude:  parseFloat(document.getElementById('mpVehLat').value),
                    altitude:  parseFloat(document.getElementById('mpVehAlt').value),
                    heading:   parseFloat(document.getElementById('mpVehHeading').value),
                    color:     document.getElementById('mpVehColor').value
                }
            };
            self._parser.execute(cmd);
            document.getElementById('mpFormVeh').style.display = 'none';
            self._refreshList();
        };

        // 清除全部
        document.getElementById('mpBtnClear').onclick = function () {
            if (confirm('确定要清除所有实体吗？')) {
                self._parser.execute({ action: 'clearAll' });
                self._refreshList();
            }
        };
    };

    MissionPanel.prototype._toggleForm = function (formId) {
        var formSat = document.getElementById('mpFormSat');
        var formVeh = document.getElementById('mpFormVeh');
        var target  = document.getElementById(formId);

        if (target.style.display === 'none' || target.style.display === '') {
            formSat.style.display = 'none';
            formVeh.style.display = 'none';
            target.style.display = 'block';
        } else {
            target.style.display = 'none';
        }
    };

    MissionPanel.prototype._refreshList = function () {
        var list = document.getElementById('mpEntityList');
        var entities = this._parser.getEntities();
        var keys = Object.keys(entities);

        if (keys.length === 0) {
            list.innerHTML = '<div class="mp-empty">暂无实体</div>';
            return;
        }

        var html = '';
        keys.forEach(function (key) {
            var rec = entities[key];
            var icon = rec.type === 'satellite' ? '🛰️' : '🚗';
            var inst = rec.instance;
            var name = inst.name || key;
            var cls = rec.type === 'satellite' ? 'sat' : 'veh';
            html += '<div class="mp-entity-item ' + cls + '">' +
                        '<span class="mp-entity-icon">' + icon + '</span>' +
                        '<span class="mp-entity-name">' + name + '</span>' +
                        '<span class="mp-entity-id">' + key + '</span>' +
                        '<button class="mp-entity-del" data-id="' + key + '">✕</button>' +
                    '</div>';
        });
        list.innerHTML = html;

        // 绑定删除按钮
        var self = this;
        var delBtns = list.querySelectorAll('.mp-entity-del');
        delBtns.forEach(function (btn) {
            btn.onclick = function () {
                var id = this.getAttribute('data-id');
                self._parser.execute({ action: 'removeEntity', data: { id: id } });
                self._refreshList();
            };
        });
    };

    /**
     * 接收 JSON 字符串（可从 Qt WebChannel 或任何来源调用）
     * @param {string} jsonStr
     */
    MissionPanel.prototype.receiveJSON = function (jsonStr) {
        this._parser.parse(jsonStr);
        this._refreshList();
        console.log('[MissionPanel] 收到外部 JSON:', jsonStr);
    };

    /**
     * 刷新实体列表（在 parser 执行操作后调用）
     */
    MissionPanel.prototype.refresh = function () {
        this._refreshList();
    };

    return MissionPanel;
})();
