# 本地配置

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
