/**
 * Satellite.js — 卫星实体类（参考 targetPlot.js 方案）
 *
 * 配置项:
 *   id, name, longitude, latitude, altitude, color
 */

var Satellite = (function () {
    'use strict';

    function Satellite(config) {
        this.id        = config.id        || 'sat-' + Date.now();
        this.name      = config.name      || '卫星';
        this.longitude = config.longitude || 0;
        this.latitude  = config.latitude  || 0;
        this.altitude  = config.altitude  || 500000;
        this.color     = config.color     || '#ff4444';

        this._entity           = null;
        this._positionProperty = null;  // SampledPositionProperty
        this._viewer           = null;
    }

    /**
     * 添加到 Cesium 场景（参考 targetPlot.js getOrCreateEntity）
     */
    Satellite.prototype.addTo = function (viewer) {
        this._viewer = viewer;
        var lng  = this.longitude;
        var lat  = this.latitude;
        var altM = this.altitude;
        var color = Cesium.Color.fromCssColorString(this.color);
        var self = this;

        try {
            // SampledPositionProperty — Cesium 按时间采样自动平滑插值
            this._positionProperty = new Cesium.SampledPositionProperty();
            this._positionProperty.forwardExtrapolationType = Cesium.ExtrapolationType.HOLD;
            this._positionProperty.addSample(
                Cesium.JulianDate.now(),
                Cesium.Cartesian3.fromDegrees(lng, lat, altM)
            );

            var modelScale = Math.max(altM * 0.01, 1000);

            this._entity = viewer.entities.add({
                id: 'sat-' + this.id,
                name: this.name,
                position: this._positionProperty,
                // 由速度自动计算朝向
                orientation: new Cesium.VelocityOrientationProperty(
                    this._positionProperty
                ),
                model: {
                    uri: '/models/satellite.glb',
                    scale: modelScale,
                    minimumPixelSize: 32,
                    maximumScale: modelScale * 2,
                    color: color
                },
                // 路径尾迹
                path: {
                    leadTime: 0,
                    trailTime: 600,
                    resolution: 5,
                    material: color.withAlpha(0.4),
                    width: 2
                },
                label: {
                    text: this.name,
                    font: '13px "Microsoft YaHei"',
                    fillColor: Cesium.Color.WHITE,
                    outlineColor: Cesium.Color.BLACK,
                    outlineWidth: 2,
                    style: Cesium.LabelStyle.FILL_AND_OUTLINE,
                    verticalOrigin: Cesium.VerticalOrigin.BOTTOM,
                    pixelOffset: new Cesium.Cartesian2(0, -24),
                    showBackground: true,
                    backgroundColor: Cesium.Color.BLACK.withAlpha(0.5)
                }
            });
        } catch (e) {
            console.warn('[Satellite] 高级特性不可用，降级:', e.message);
            // 降级：SampledPositionProperty + 简单光点
            this._positionProperty = new Cesium.SampledPositionProperty();
            this._positionProperty.forwardExtrapolationType = Cesium.ExtrapolationType.HOLD;
            this._positionProperty.addSample(
                Cesium.JulianDate.now(),
                Cesium.Cartesian3.fromDegrees(lng, lat, altM)
            );
            this._entity = viewer.entities.add({
                id: 'sat-' + this.id,
                name: this.name,
                position: this._positionProperty,
                point: {
                    pixelSize: 10,
                    color: color,
                    outlineColor: Cesium.Color.WHITE,
                    outlineWidth: 2
                },
                label: {
                    text: this.name,
                    font: '13px "Microsoft YaHei"',
                    fillColor: Cesium.Color.WHITE
                }
            });
        }

        console.log('[Satellite] 添加完成:', this.id);
    };

    /**
     * 更新卫星位置 — 追加采样点，Cesium 自动平滑插值
     * （参考 targetPlot.js updateEntityPosition）
     */
    Satellite.prototype.update = function (data) {
        if (data.longitude !== undefined) this.longitude = data.longitude;
        if (data.latitude  !== undefined) this.latitude  = data.latitude;
        if (data.altitude  !== undefined) this.altitude  = data.altitude;

        this._positionProperty.addSample(
            Cesium.JulianDate.now(),
            Cesium.Cartesian3.fromDegrees(
                this.longitude, this.latitude, this.altitude
            )
        );
    };

    /**
     * 从场景中移除
     */
    Satellite.prototype.remove = function () {
        if (this._viewer && this._entity) {
            this._viewer.entities.remove(this._entity);
        }
        this._entity           = null;
        this._positionProperty = null;
        this._viewer           = null;
    };

    return Satellite;
})();
})();
