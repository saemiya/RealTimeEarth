/**
 * Vehicle.js — 车辆实体类
 *
 * 配置项:
 *   id        : 唯一标识
 *   name      : 显示名称
 *   longitude : 经度 (度)
 *   latitude  : 纬度 (度)
 *   altitude  : 高度 (米), 默认 0
 *   color     : 标记颜色, 默认 "#4488ff"
 *   heading   : 朝向角度 (度), 默认 0
 */

var Vehicle = (function () {
    'use strict';

    /**
     * @param {object} config
     */
    function Vehicle(config) {
        this.id        = config.id        || 'veh-' + Date.now();
        this.name      = config.name      || '车辆';
        this.longitude = config.longitude || 0;
        this.latitude  = config.latitude  || 0;
        this.altitude  = config.altitude  || 0;
        this.color     = config.color     || '#4488ff';
        this.heading   = config.heading   || 0;

        this._entity   = null;
        this._label    = null;
        this._path     = null;
        this._pathPositions = [];  // 历史轨迹
    }

    /**
     * 添加到 Cesium 场景
     * @param {Cesium.Viewer} viewer
     */
    Vehicle.prototype.addTo = function (viewer) {
        this._viewer = viewer;
        var position = Cesium.Cartesian3.fromDegrees(
            this.longitude, this.latitude, this.altitude
        );
        var headingRad = Cesium.Math.toRadians(this.heading);
        var hpr = new Cesium.HeadingPitchRoll(headingRad, 0, 0);

        // 车辆 3D 模型
        this._entity = viewer.entities.add({
            position: position,
            orientation: Cesium.Transforms.headingPitchRollQuaternion(position, hpr),
            model: {
                uri: '/models/vehicle.glb',
                scale: 3.0,
                minimumPixelSize: 24,
                color: Cesium.Color.fromCssColorString(this.color)
            },
            label: {
                text: this.name,
                font: '12px "Microsoft YaHei"',
                fillColor: Cesium.Color.WHITE,
                outlineColor: Cesium.Color.BLACK,
                outlineWidth: 2,
                style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                pixelOffset: new Cesium.Cartesian2(0, -20),
                scale: 0.85
            }
        });

        this._pathPositions.push(position);
        console.log('[Vehicle] 添加完成:', this.id);
    };

    /**
     * 更新车辆位置
     * @param {object} data - { longitude, latitude, altitude, heading }
     */
    Vehicle.prototype.update = function (data) {
        if (data.longitude !== undefined) this.longitude = data.longitude;
        if (data.latitude  !== undefined) this.latitude  = data.latitude;
        if (data.altitude  !== undefined) this.altitude  = data.altitude;
        if (data.heading   !== undefined) this.heading   = data.heading;

        var position = Cesium.Cartesian3.fromDegrees(
            this.longitude, this.latitude, this.altitude
        );
        var headingRad = Cesium.Math.toRadians(this.heading);

        if (this._entity) {
            this._entity.position = position;
            this._entity.orientation = Cesium.Transforms.headingPitchRollQuaternion(
                position, new Cesium.HeadingPitchRoll(headingRad, 0, 0)
            );
        }

        this._pathPositions.push(position);
    };

    /**
     * 从场景中移除
     */
    Vehicle.prototype.remove = function () {
        if (this._viewer) {
            if (this._entity) this._viewer.entities.remove(this._entity);
        }
        this._entity = null;
        this._label  = null;
        this._path   = null;
        this._viewer = null;
    };

    return Vehicle;
})();
