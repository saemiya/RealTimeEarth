# 本地配置

## 辐射源数据库

文件选择、解析、SHA-256、数据库初筛与工作流表的写入均在 Qt 后端完成。页面只绘制后端返回的有限抽样点，并显示数据库候选、AI 候选和人工结论。点击“运行 AI 识别”才会从 Qt 后端将该组的聚合参数和最多 64 个轨迹摘要点发送至本地配置的 AI 接口；不会发送整个二进制文件。人工复核必须填写操作人和依据，保存后才可加入重点目标库。操作人是手工填写的标签，当前没有登录鉴权，不应当作经认证的身份。

辐射源 AI 请求默认使用 `[AiConfig]` 的 `BaseUrl`、`ApiKey`、`Model`；部署时也可分别用进程环境变量 `GIS_AI_BASE_URL`、`GIS_AI_API_KEY`、`GIS_AI_MODEL` 覆盖。

工作流表结构见 `db/radiation_workflow.sql`，运行时由 `ensureWorkflowSchema()` 自动创建。首次导入新内容时创建批次；再次载入 SHA-256 相同的文件时，Qt 后端联查 `import_batches`、`observed_source_groups`、`review_decisions`、`classification_results`、`priority_target_observations` 和 `priority_targets`，复用历史观测组与人工结论，不重复写入批次。旧版本已产生多个相同文件批次时，每组优先恢复最近一次人工复核，未复核组使用最新批次。文件内组号只在该文件的导入批次中唯一。重点目标列表对人工类型相同的已复核观测组提供“确认关联当前组”，仍须人工核对轨迹与时间，不会仅凭组号自动合并。AI 排序分不是概率，现有特征是未经核实的模拟演示映射。

读取辐射源文件时，后端会按每组少量代表观测值查询 `realtime_gis_map`，点击分组时再读取数据库图片。请在本机 `IniConfig.ini` 的 `[DatabaseConfig]` 中填写 `Host`、`Port`、`Database`、`User`、`Password`。也可用进程环境变量 `GIS_DB_USER` 和 `GIS_DB_PASSWORD` 覆盖用户名和密码。应用构建时会将本地 INI 复制到输出目录；直接运行已有构建时，需同步更新输出目录下的 `Config/IniConfig.ini`。

顶栏“重点目标库”只列出当前打开文件关联的目标。可编辑目标名称、关注级别和备注；Qt 后端通过文件 SHA-256 联查批次、观测组与目标关联，校验旧值后事务更新，并在 `priority_target_edits` 保存修改前后内容、修改人及原因。设备类型仍由辐射源详情中的人工复核修改，以保持分类历史一致。一个目标若关联其他文件，修改名称、级别或备注会同时影响那些文件中的同一目标。

没有匹配特征时列表显示“数据库未匹配”；数据库连接失败时导入会报错，避免地球点位与持久化观测记录不一致。现有 16 组特征是模拟演示映射，未核实的结果在详情中标为候选。单组重点目标的人工类型修正会同步更新目标类型；目标关联多个观测组时，需先人工调整关联才能改成不同类型。

构建前将 `IniConfig.example.ini` 复制为 `IniConfig.ini`，然后按需填写 `AiConfig` 中的 `ApiKey`。`IniConfig.ini` 只在本机使用，已被仓库根目录的 `.gitignore` 排除。

PowerShell 示例：

```powershell
Copy-Item Main/Config/IniConfig.example.ini Main/Config/IniConfig.ini
```

## 全球地名与境界

天地图的全球中文影像注记（`cia_w`）与全球境界（`ibo_w`）使用浏览器端 tk。复制 `Main/js/mapService.example.js` 为 `Main/js/mapService.local.js`，填写自己的 `tiandituTk`；本地文件已被 Git 忽略。右侧工具栏的“地”按钮可显示或隐藏地名与境界。在线底图下加载天地图图层，离线底图下暂不请求网络图层。

```powershell
Copy-Item Main/js/mapService.example.js Main/js/mapService.local.js
```

tk 需要在天地图控制台创建为“浏览器端”许可；“服务器端”许可直接在网页中请求 WMTS 会返回权限类型错误。

天地图返回 HTTP 429、错误码 `302010` 和“该 tk 已限流”时，说明请求配额或访问频率已触发限制，并非 tk 格式错误。程序会暂停注记请求 15 分钟，期间可点击“地”手动重试；请在天地图控制台查看资源统计和许可配额。HTTP 401/403 才提示检查应用类型与授权域名。浏览器取不到具体状态时会显示通用网络/服务错误。
