/**
 * JsonParser.js — JSON 指令解析与分发
 *
 * 支持的动作:
 *   addSatellite  - 添加卫星
 *   addVehicle    - 添加车辆
 *   removeEntity  - 移除实体
 *   clearAll      - 清除所有实体
 *   updateEntity  - 更新实体位置
 *
 * JSON 格式示例:
 *   { "action": "addSatellite", "data": { "id": "sat-1", "name": "卫星A", ... } }
 *   { "action": "addVehicle",   "data": { "id": "veh-1", "name": "车辆1", ... } }
 */

var JsonParser = (function () {
    'use strict';

    function JsonParser(viewer) {
        this._viewer   = viewer;
        this._entities = {};       // 实例级实体表（每个 parser 独立）
        this._handlers = {};
        this._setupDefaultHandlers();
    }

    /**
     * 注册默认指令处理器
     */
    JsonParser.prototype._setupDefaultHandlers = function () {
        var self = this;

        // ---- 添加卫星 ----
        this._handlers.addSatellite = function (data) {
            if (!data.id) { console.warn('[JsonParser] 卫星缺少 id'); return; }
            if (self._entities[data.id]) {
                console.warn('[JsonParser] 实体已存在:', data.id);
                return;
            }
            var sat = new Satellite(data);
            sat.addTo(self._viewer);
            self._entities[data.id] = { type: 'satellite', instance: sat };
            console.log('[JsonParser] 卫星已添加:', data.id, data.name);
        };

        // ---- 添加车辆 ----
        this._handlers.addVehicle = function (data) {
            if (!data.id) { console.warn('[JsonParser] 车辆缺少 id'); return; }
            if (self._entities[data.id]) {
                console.warn('[JsonParser] 实体已存在:', data.id);
                return;
            }
            var veh = new Vehicle(data);
            veh.addTo(self._viewer);
            self._entities[data.id] = { type: 'vehicle', instance: veh };
            console.log('[JsonParser] 车辆已添加:', data.id, data.name);
        };

        // ---- 移除实体 ----
        this._handlers.removeEntity = function (data) {
            var rec = self._entities[data.id];
            if (!rec) { console.warn('[JsonParser] 实体不存在:', data.id); return; }
            rec.instance.remove();
            delete self._entities[data.id];
            console.log('[JsonParser] 实体已移除:', data.id);
        };

        // ---- 清除全部 ----
        this._handlers.clearAll = function () {
            Object.keys(self._entities).forEach(function (key) {
                self._entities[key].instance.remove();
            });
            self._entities = {};
            console.log('[JsonParser] 全部实体已清除');
        };

        // ---- 更新实体位置 ----
        this._handlers.updateEntity = function (data) {
            if (!data.id) { console.warn('[JsonParser] updateEntity 缺少 id'); return; }
            var rec = self._entities[data.id];
            if (!rec) {
                // 安全网：实体不存在则自动按卫星创建
                console.warn('[JsonParser] 实体不存在, 自动创建卫星:', data.id);
                var sat = new Satellite(data);
                sat.addTo(self._viewer);
                self._entities[data.id] = { type: 'satellite', instance: sat };
                return;
            }
            rec.instance.update(data);
        };
    };

    /**
     * 解析 JSON 字符串并执行
     * @param {string} jsonStr - JSON 字符串
     */
    JsonParser.prototype.parse = function (jsonStr) {
        var cmd;
        try {
            cmd = JSON.parse(jsonStr);
        } catch (e) {
            console.error('[JsonParser] JSON 解析失败:', e.message);
            return;
        }
        this.execute(cmd);
    };

    /**
     * 执行已解析的指令对象
     * @param {object} cmd - { action: string, data: object }
     */
    JsonParser.prototype.execute = function (cmd) {
        if (!cmd || !cmd.action) {
            console.warn('[JsonParser] 无效指令, 缺少 action');
            return;
        }
        var handler = this._handlers[cmd.action];
        if (handler) {
            handler(cmd.data || {});
        } else {
            console.warn('[JsonParser] 未知指令:', cmd.action);
        }
    };

    /**
     * 注册自定义指令处理器
     * @param {string} action
     * @param {function} handler
     */
    JsonParser.prototype.registerHandler = function (action, handler) {
        this._handlers[action] = handler;
    };

    /**
     * 获取所有已注册实体
     */
    JsonParser.prototype.getEntities = function () {
        return this._entities;
    };

    return JsonParser;
})();
