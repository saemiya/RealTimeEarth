# realtime_gis_map 数据库模块

`RealtimeGisMapDatabase` 是可供 Qt 主程序和插件链接的静态库，访问 MySQL 8 中的 `realtime_gis_map`。它操作两张表：`radiation_source_device_images`（图片 BLOB）与 `radiation_source_feature_profiles`（RF、PW、PRI、DOA 特征）。所有公开函数及参数单位都写在 [`realtimegismapdatabase.h`](realtimegismapdatabase.h) 中。

工作流扩展位于 `radiationworkflowdatabase.cpp`，运行时用 `ensureWorkflowSchema` 创建七张工作流表。公开函数包括 `saveImportBatch`（原子保存文件批次、观测组和数据库候选）、`saveAiResult`（追加 AI 候选）、`saveReviewDecision`（按版本追加人工复核）、`createPriorityTarget`（从已复核组创建重点目标）、`priorityTargetsForFile`（联查当前文件的目标）、`updatePriorityTarget`（事务更新目标并保存修改历史）、`groupWorkflow`（读取三类结果）、`groupAiInput`（读取聚合特征）和 `priorityTargets`（列出目标）。前述类型与新工作流结构体统一定义在仓库根目录 `include/RealtimeGisMapTypes.h` 和 `include/RadiationWorkflowTypes.h`。

## 功能

- `open`、`close`、`isOpen`：管理本实例的数据库连接。
- `ensureSchema`：按 `db/radiation_source_catalog.sql` 创建缺失的数据表。
- `saveImage`、`saveFeature`：按编号新增或更新图片/特征，使用预编译 SQL。
- `saveImageAndFeature`：事务写入，失败回滚。
- `imageById`、`featureBySourceIndex`：按编号读取完整记录。
- `matchRadiation`：用 RF/PW/PRI/DOA 范围匹配图片元数据；只有需要图片时再调用 `imageById` 读取 BLOB。

模块不会自动连接、读取或修改数据库。调用方应在实际需要时构造实例并传入账号。密码只在运行时传入，不要写进源码或提交到 Git。当前 Qt 安装没有 `QMYSQL` 插件时，Windows 版本会自动尝试 `QODBC` 与本机的 `MySQL ODBC 8.0 Unicode Driver`；其他环境可在配置中指定可用驱动。若使用 ODBC，部署机器也需要对应的 MySQL ODBC 驱动。

## 使用示例

```cpp
#include "realtimegismapdatabase.h"

RealtimeGisMapDatabase database;
GisDatabaseConfig config;
config.userName = qEnvironmentVariable("GIS_DB_USER");
config.password = qEnvironmentVariable("GIS_DB_PASSWORD");

QString error;
if (!database.open(config, &error) || !database.ensureSchema(&error)) {
    // 在界面中显示 error，并中止本次数据库操作。
    return;
}

GisRadiationObservation observation;
observation.rfMhz = 900.0;
observation.pwNs = 500;
observation.priNs = 50000;
observation.doaAzimuthDeg = 10.0;

const auto matches = database.matchRadiation(observation, 10, false, &error);
if (!matches.isEmpty()) {
    GisDeviceImage image;
    database.imageById(matches.first().feature.imageId, &image, &error);
    // image.imageData 是从数据库读取的原始图片字节。
}
```

上例中的参数只是接口示范，可能不命中已有特征。`verifiedOnly=true` 仅返回已人工核实的特征；当前 16 条示例数据都标记为 `synthetic_demo`、`is_verified=0`。匹配分数仅用于排序，不能当成设备识别概率。

在调用方的 `.pro` 中加入 `QT += sql`、头文件目录和静态库链接，例如：

```qmake
QT += sql
INCLUDEPATH += $$PWD/../lib/RealtimeGisMap
CONFIG(debug, debug|release) {
    LIBS += -L$$PWD/../lib/RealtimeGisMap/Debug -lRealtimeGisMapd
} else {
    LIBS += -L$$PWD/../lib/RealtimeGisMap/Release -lRealtimeGisMap
}
```

数据库连接属于创建它的线程；请在同一线程使用该实例。若在工作线程查询，为每个线程创建自己的 `RealtimeGisMapDatabase`。数据库访问为同步调用，前端主线程应避免执行耗时的 BLOB 读取或批量写入。
