# 模拟辐射源数据

## 中国境内 16 部辐射源演示

`radiation_sources_china_16.bin` 是可直接通过顶部“读取数据”打开的独立文件：16 组、751 条观测，移动载体每组 44–56 条、固定雷达每组 24 条，记录按 `RadiationSourceDesc` 的 348 字节大端结构连续存放。未覆盖原有的 32 组项目样例，也不会在软件启动时自动加载。

1–16 号分别对应 `radiation_source_images/manifest.csv` 中的 16 张设备示意图；RF/PW/PRI/DOA 使用数据库演示特征的参数基准和小幅组内波动。飞机、无人机、直升机、舰船与移动车载设备各有 5–6 个航点，经平滑曲线连接并按距离等距采样，形成转向、绕行和巡航轨迹；固定雷达保持原地，卫星使用连续的星下点轨迹。陆地载体与固定雷达的模拟位置位于中国境内，舰船位于渤海。所有位置、轨迹和设备对应关系均为**虚构演示数据**，不能作为真实设备定位或识别结论。

`radiation_sources_china_16.csv` 提供逐条可读参数，`radiation_sources_china_16_manifest.json` 给出各组名称、数量、航点、航程、起止位置及 SHA-256。运行 `python tools/generate_china_radiation_sources.py` 可确定性地重新生成；生成器会回读并校验二进制布局、时间顺序、位置范围与模拟速度。

读取文件后，底部时间轴使用整份文件的最早与最晚 TOA。每组地图军标按数据库候选类别（人工复核后按人工结论）显示；拖动时间轴时，军标沿抽样航迹按时间插值移动，航迹点始终保留作位置参考。

## 东南亚海域密集点位演示

`radiation_sources_maritime.bin` 是按参考截图的**空间密度与航路形态**生成的合成演示数据：22 组、9,460 个定位点，绿色系航路与近港密集区为主，辅以蓝色和橙色航空/无人机点位。覆盖约东经 96°–132°、南纬 10°–北纬 24°。它不是实时观测或真实船舶/飞机位置。

在顶部“读取数据”选择此 `.bin` 文件即可显示；程序启动时不会自动加载。每组记录数低于前端的 3,000 点抽样上限，因此可全部显示。`radiation_sources_maritime_manifest.json` 保存每组数量及基础参数，`radiation_sources_maritime_preview.png` 是无底图分布预览。执行 `python tools/generate_maritime_radiation_sources.py` 可重复生成相同数据。

文件与下述项目样例一样，逐条采用 348 字节、大端、1 字节对齐的 `RadiationSourceDesc` 结构；为避免改变当前“加载项目样例”的行为，它是独立文件。

## 原有 32 部载体样例

此前生成的 16 张设备示意图见 [`radiation_source_images/manifest.csv`](radiation_source_images/manifest.csv)；它们尚未扩展到本次 32 部载体样例。

16 张图片及其 1–16 号模拟参数可导入 MySQL `realtime_gis_map`，按 RF/PW/PRI/DOA 查询图片；表结构、导入与查询方法见 [`../db/README.md`](../db/README.md)。该映射仅供演示，不代表真实设备识别。

运行 `python tools/generate_radiation_sources.py` 可重建本目录中的数据。现有样例为 **32 部辐射源**（`radiationSourceIndex=1..32`），每部固定 **12–30 条**观测，共 **679 条**。包含飞机、舰船、无人机、直升机各 8 部；记录数由源编号确定，重复生成可得到相同数据。

- `radiation_sources_desc.bin`：按 `include/LoadData.h` 中 `RadiationSourceDesc` 的 **348 字节、1 字节对齐**布局逐条拼接，不含帧头或 `RadiationSourceExtraInfo`。整数采用大端字节序，与项目现有协议解析代码一致。按源连续存放，同组观测序号从 1 开始；第 `n` 条记录的字节偏移为 `n × 348`（从 0 开始）。现有文件为 **236,292 字节**。
- `radiation_sources.csv`：同一批记录的逐条可读表，RF 为 MHz，PW/PRI 为 ns，DOA 方位角/俯仰角为度，经纬度为度。
- `radiation_sources_manifest.json`：记录 32 组的 `startRecord`、数量、载体类型、运动参数和地理包围范围，供地球界面按组读取。

32 组 RF/PW/PRI/DOA 基准值按源编号分开，组内仅有小幅测量波动。各载体使用球面大圆步进和缓变航向：飞机约 690 km/h、每 60 秒采样；舰船约 30 km/h、每 300 秒采样；无人机约 135 km/h、每 90 秒采样；直升机约 220 km/h、每 60 秒采样。速度和高度随时间小幅平滑变化，`firstInterceptTime` 依次递增。经纬度与航迹均为**全球虚构演示数据**，不是实际测量位置，也未按真实航路或水文条件规划。

二进制与逐条 CSV 是本地生成产物，已列入 `.gitignore`；需要数据时运行生成器即可。

地图启动时辐射源图层为空，不会自动读取项目样例。只有用户点击“加载项目样例”后，页面才请求 `/api/radiation/meta` 和 `/api/radiation/points`。Qt 内嵌服务（9090）与 `node Main/server.js` 开发服务（8080）按清单中的 `startRecord` 读取变长分组。点位接口返回每点 21 字节：辐射源编号 `uint8`、经度 `int32 LE`（微度）、纬度 `int32 LE`（微度）、观测序号 `uint32 LE`、首次截获时间 `uint32 LE`（UTC 秒，作为 TOA 排序依据）、高度 `uint32 LE`（米）；支持 `west/south/east/north/maxPoints` 查询参数。当前样例只有 679 点，可完整显示。

顶部“读取数据”通过 Qt 原生文件选择器选择本机 `.bin`/`.dat` 文件。Qt 后端分块读取、计算 SHA-256、按 `radiationSourceIndex` 分类、抽样地图点位、与数据库比对并保存批次和观测组；前端只展示后端返回的数据。滑块开关独立控制点位显隐。点击分类行会按首次截获时间连接该组点位、以绿色呼吸高亮，并将相机移到该组中心上方 200 km；再次点击取消。项目样例提供 32 组分类显控，只有手动点击才导入。文件必须是连续的 348 字节 `RadiationSourceDesc` 记录。

核心偏移：RF 标称值 36、PRI 标称值 84、PW 标称值 228、DOA 方位角 280、俯仰角 282、定位信息 284、结束码 346。生成器会检查布局、总大小、每组数量及取值范围。若要作为完整的 `PanoramaScanData` 帧传输，还需另外封装帧头、`RadiationSourceInfo.extraInfo` 和帧尾。
