# 项目结构与功能说明

更新日期：2026-10-28。本文按当前源码和本次入口调整整理；“已下线”表示不再参与构建或运行，不代表磁盘上的历史文件已经删除。

## 项目结构

| 路径 | 作用 |
| --- | --- |
| `RealTimeGISMap.pro` | qmake 顶层工程，按 `lib` → `Plugin` → `Main` 顺序构建。 |
| `lib/` | 通用库：INI 配置、`realtime_gis_map` 数据库访问、插件接口与消息总线、自定义控件、消息框、线程/文件工具、SocketManager。 |
| `Plugin/GisServer/` | 当前唯一参与构建的插件，提供态势地球、HTTP/WebSocket 服务和卫星数据处理。 |
| `Main/` | `DemoMain` 主程序、Cesium 页面、前端脚本、样式、模型及运行配置。 |
| `include/` | 遥测、卫星和业务帧的二进制协议结构。 |
| `npcapsdk/` | Windows Npcap 开发文件，供网络接收模块使用。 |
| `tools/` | 编译辅助脚本和小型编译检查代码。 |

`Plugin/Ground/` 与 `Plugin/OperationsCtrl/` 仍保留历史源码，但已从 `Plugin/Plugin.pro` 移出。主程序仅识别 `GisServer`，因此旧构建目录中残留的 GroundPlugin/OperationsCtrl DLL 也不会加载。

## 启动流程

1. `Main/main.cpp` 初始化 Qt WebEngine、日志与深色样式，创建主窗口。
2. `Main/mainwindow.cpp` 创建无边框窗口，在内容区加载 `plugins/GisServer.dll`，启动后直接显示态势地球，不再显示“地面 / 态势 / 运控”主页。
3. GisServer 启动本地 HTTP 服务 `127.0.0.1:9090`、WebSocket 服务 `8081`，并让 QWebEngineView 加载态势页面。
4. Ground 使用的 Node.js 解析服务（9091）及辐射源展示服务（8088）不再随主程序启动，也不再由 `Main/Main.pro` 复制到输出目录。

如果 GisServer DLL 缺失、被配置禁用或加载失败，主窗口会显示错误提示；`Main/Config/IniConfig.ini` 中的 `GisServer=1` 控制其启用状态。

## 当前功能

| 模块 | 已有能力 | 主要实现 |
| --- | --- | --- |
| 态势地球 | Cesium 2D/3D 地球、本地蓝紫色 2K 星云星空盒与完整地球初始视角、在线/离线底图切换、天地图全球地名与境界叠加及开关、地点或坐标搜索、视角复位、鼠标坐标与相机高度显示；滚轮放大时鼠标处白色四角框扩散，缩小时收紧；2D 自动停止自转，返回 3D 后恢复，右侧工具栏可手动开关旋转。 | `Main/index.html`、`Main/js/mapConfig.js`、`Main/js/worldLabels.js` |
| 卫星控制界面 | 深色态势地图布局、卫星目录搜索与类型筛选、关注目标列表随条数调整高度并支持滚动浏览（每次最多渲染 30 条）、目标详情与总览卡片、左右面板独立关闭和恢复、右侧工具栏。未加载文件时显示实时时间轴；加载辐射源文件后，时间轴切换为整份文件的最早至最晚 TOA，并可拖动回放。 | `Main/index.html`、`Main/css/mission-shell.css`、`Main/js/missionShell.js` |
| 卫星与目标展示 | 接收目标数据，在地球上显示卫星/其他目标，展示详情、跟随目标，按卫星类型和星座筛选可见性。 | `Main/js/targetPlot.js`、`Main/js/targetManager.js` |
| 轨道计算 | 导入 OMM 目录，使用 SGP4/Worker 计算卫星位置、运动和轨道显示；提供过境预测相关代码。 | `Main/js/ommImporter.js`、`Main/js/sgp4.js`、`Main/js/sgp4Worker.js`、`Main/js/targetPlot.js` |
| 实时数据 | 从 KeepTrack 获取卫星数据并分批推送到前端；监听 UDP 60003，解析 `SatelliteStruct` 后通过 WebSocket 广播。 | `Plugin/GisServer/KeepTrackFetcher.cpp`、`Plugin/GisServer/MainWindow.cpp`、`Plugin/GisServer/WsServer.cpp` |
| 辐射源数据 | 启动时不读取模拟辐射源；顶部“读取数据”由 Qt 原生文件选择器打开本机 `RadiationSourceDesc` 二进制文件，Qt 后端分块解析、统计、抽样、计算 SHA-256 和文件时间范围并落库，抽样时保留各组最早和最晚的定位点。前端按数据库候选或人工结论绘制分类军标，航迹点保持可见；拖动时间轴时军标按 TOA 沿航段匀速插值移动。逐组显隐与点击军标选中分组均可使用；点击分类可显示呼吸高亮轨迹，并跳转至该组中心上方 200 km。项目样例仅在手动点击后导入。 | `Plugin/GisServer/RadiationFileImporter.cpp`、`Main/js/radiationSymbols.js`、`Main/js/radiationSources.js`、`Main/js/radiationFile.js` |
| 辐射源特征库 | MySQL `realtime_gis_map` 中按图片与数值特征分表保存 16 张设备示意图及模拟 RF/PW/PRI/DOA 范围；加载辐射源文件或项目样例时逐组对比数据库并记录候选类型，点击分组后在右侧按需读取数据库图片并展示 RF/PW/PRI/DOA 等数据。未匹配或数据库不可用时明确提示。现有映射仅为未经真实设备验证的演示数据。 | `lib/RealtimeGisMap/`、`Plugin/GisServer/HttpServer.cpp`、`Main/js/radiationFile.js`、`db/radiation_source_catalog.sql` |
| 辐射源识别工作流 | Qt 后端保存导入批次、观测组、数据库初筛、按需调用 AI 得到最多 3 个候选、人工复核历史和重点目标。右侧面板显示三种结果，人工结论为最终显示类型；已复核观测组可加入重点目标库，后续观测组可由人确认关联。顶栏重点目标库管理按当前文件筛选目标，允许修改名称、关注级别和备注并记录修改历史。相关结构体统一放在 `include/`。 | `lib/RealtimeGisMap/radiationworkflowdatabase.cpp`、`Plugin/GisServer/RadiationWorkflowHttp.cpp`、`Plugin/GisServer/RadiationAiClassifier.cpp`、`Main/js/priorityTargetManager.js`、`include/RadiationWorkflowTypes.h`、`db/radiation_workflow.sql` |
| 地图工具与标绘 | 分组标绘面板提供飞向指定位置、距离/面积测量、复制坐标；点、线、面、圆、文字及军标绘制；军标面板支持按项删除和删除最近军标；标绘 JSON 导入/导出。 | `Main/index.html`、`Main/js/app.js`、`Main/js/PlotManager.js` |
| AI 地球控制 | 前端对话面板调用本地 `/api/ai/chat`；后端读取 INI 中的兼容接口配置，解析地图控制指令。 | `Main/js/aiChat.js`、`Plugin/GisServer/AiChatService.cpp` |
| 本地接口 | HTTP 静态资源及 `/api/ping`、`/api/data`、`/api/clear`、`/api/satellite`、`/api/satellites`、`/api/catalog`、`/api/keeptrack/fetch`、`/api/ai/chat`；WebSocket 推送实时状态。 | `Plugin/GisServer/HttpServer.cpp`、`Plugin/GisServer/WsServer.cpp` |
| 数据回放基础设施 | 录制器、回放控制器、回放对话框和前端进度控件的代码仍在 GisServer；当前地球窗口未将 `onReplayClicked()` 接到可见按钮，不能视为已完整开放的用户流程。 | `Plugin/GisServer/UdpRecorder.cpp`、`Plugin/GisServer/ReplayController.cpp`、`Plugin/GisServer/ReplayDialog.cpp` |

`TaskPanel`、设备管理对话框和 `TargetManager` 等类保留在 GisServer 源码中；是否出现在当前页面应以 `Plugin/GisServer/MainWindow.cpp` 和 `Main/index.html` 的实际连接为准。在线地图、KeepTrack 和 AI 功能需要各自的网络服务及配置。

## 已下线模块的原有功能

| 模块 | 调整前的主要功能 | 当前状态 |
| --- | --- | --- |
| Ground | 地面数据文件检索、分页、文件监控、业务帧解析及统计；配套 9091 解析页面和 8088 辐射源展示。 | 不构建、不加载；专用 Node.js 服务不启动。源码与辅助页面文件暂留。 |
| OperationsCtrl | 运控菜单、UDP/TCP 服务端与客户端数据接收和日志；其他任务、目标、星座等菜单多为开发中占位页。 | 不构建、不加载；源码暂留。 |

## 构建与运行依赖

- Qt 5（工程使用 Widgets、WebEngine、Network、WebSockets 等模块），qmake 构建。
- `lib/RealtimeGisMap` 另外使用 Qt SQL；连接 MySQL 需要 `QMYSQL` 插件，或 Windows 上的 `QODBC` 插件与 MySQL ODBC 8.0 Unicode 驱动。
- CesiumJS 位于 `Main/node_modules/cesium/`，态势页面通过本地 HTTP 服务读取静态资源。
- Windows 构建还需要 MSVC 或 MinGW，以及项目内的 Npcap SDK 链接库。
- 本次调整后主程序不再要求 Node.js 来启动 Ground 的两个辅助服务。
- 全球地名与境界在线图层需要天地图“浏览器端” tk，配置方式见 `Main/Config/README.md`；本机密钥文件不提交到 Git。
