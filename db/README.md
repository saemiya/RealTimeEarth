# 辐射源图片与特征库

## 观测、复核与重点目标工作流

`radiation_workflow.sql` 描述七张新增表：`import_batches`、`observed_source_groups`、`classification_results`、`review_decisions`、`priority_targets`、`priority_target_observations`、`priority_target_edits`。Qt 在首次导入时自动建表。一次文件中的组号不等于跨文件的同一目标；`observation_id` 才是持久观测组主键。数据库候选、AI 候选和人工复核分别保存，人工结论是页面最终类型。重点目标须从已复核观测组创建，目标和观测组通过关联表连接。目标名称、关注级别和备注的修改历史记录在 `priority_target_edits`。

同一文件 SHA-256 再次加载时会恢复已入库的观测组和人工结论，不重复创建批次。AI 结果只提供排序候选，需人工复核。操作人目前由界面填写，尚无身份认证。

Qt/C++ 调用方可使用 [`lib/RealtimeGisMap`](../lib/RealtimeGisMap/README.md) 中的数据库模块；本页介绍批量导入与命令行查询。

目标数据库：本机 MySQL 8 的 `realtime_gis_map`。运行 `tools/radiation_source_catalog.py import` 后，脚本会创建两张 InnoDB 表：

- `radiation_source_device_images`：16 张 PNG 的文件名、设备示意名称、类别、SHA-256、字节数及 `LONGBLOB` 图片内容。
- `radiation_source_feature_profiles`：从 `data/radiation_sources_desc.bin` 中的 1–16 号 `RadiationSourceDesc` 记录提取 RF、PW、PRI、DOA 范围和观测数，通过 `image_id` 外键关联图片；RF、PW、PRI 范围建有索引。

这些图片与特征的关联是**模拟演示映射**。当前 32 组模拟数据的载体类别与 16 张图片名称并不完全对应，数据库将特征标记为 `synthetic_demo`、`is_verified=0`。DOA 也随观测位置变化，不能单独作为设备固有特征。真实设备识别前，需要替换为经过核实的特征与图片对应关系。

## 导入

推荐先用 MySQL 自带的 `mysql_config_editor` 交互保存登录信息，避免把密码写进命令或 Git：

```powershell
& 'C:\Program Files\MySQL\MySQL Server 8.0\bin\mysql_config_editor.exe' set --login-path=gis_catalog --host=127.0.0.1 --user=root --password
python tools/radiation_source_catalog.py --login-path gis_catalog import
```

也可以通过 `--defaults-extra-file` 指定本机 MySQL 选项文件，或使用 `--user` 配合客户端已有的认证配置。脚本**只连接现有的** `realtime_gis_map`，不会创建数据库；若目标表中已有不同数据则中止，不会覆盖。再次运行且图片和来源文件一致时，只校验并报告无需重复写入。

导入前可不连接数据库预览提取的 16 项参数：

```powershell
python tools/radiation_source_catalog.py preview
```

## 按参数查图片

参数单位：RF 为 MHz，PW 和 PRI 为 ns，DOA 为度。`--doa-el-deg` 可选。查询要求各参数都落在已登记范围内；未命中时不会随意返回最接近的一张。排序分数仅用于多个演示特征同时命中时排序，不是设备识别置信度。

```powershell
python tools/radiation_source_catalog.py --login-path gis_catalog match `
  --rf-mhz 900 --pw-ns 500 --pri-ns 50000 --doa-az-deg 10 --doa-el-deg 5 `
  --output-image data/match_preview.png
```

不传 `--output-image` 时只返回图片编号、名称、文件名和分数。传入后从数据库的 BLOB 字段取回 PNG 并写入指定路径。

也可直接从二进制文件的一条记录读取参数；`--record-index` 从 0 开始，查询不会使用源编号作为匹配条件：

```powershell
python tools/radiation_source_catalog.py --login-path gis_catalog match `
  --record-file data/radiation_sources_desc.bin --record-index 0 `
  --output-image data/match_preview.png
```
