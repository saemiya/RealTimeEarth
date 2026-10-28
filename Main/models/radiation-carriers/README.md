# 辐射源载体模型

此目录包含五个独立的 glTF 2.0 二进制模型（GLB），由项目脚本生成，无外部贴图或网络依赖：

外形预览见 [preview.png](preview.png)。

| 类型 | 文件 | Cesium URL |
| --- | --- | --- |
| 飞机 | `airplane.glb` | `/models/radiation-carriers/airplane.glb` |
| 舰船 | `ship.glb` | `/models/radiation-carriers/ship.glb` |
| 无人机（四旋翼） | `drone.glb` | `/models/radiation-carriers/drone.glb` |
| 直升机 | `helicopter.glb` | `/models/radiation-carriers/helicopter.glb` |
| 卫星 | `satellite.glb` | `/models/radiation-carriers/satellite.glb` |

模型采用 Y 轴向上、+Z 朝机头或船头的本地坐标。飞机、舰船和直升机按近似米制尺寸制作；无人机与卫星也可用 `model.scale` 调整大小。它们是低多边形示意模型，适合态势显示，不用于精确外形识别。

```js
viewer.entities.add({
    position: Cesium.Cartesian3.fromDegrees(116.4, 39.9, 10000),
    model: {
        uri: '/models/radiation-carriers/airplane.glb',
        scale: 1,
        minimumPixelSize: 48
    }
});
```

在项目根目录执行 `node tools/generate_cesium_models.js` 可重新生成文件。
