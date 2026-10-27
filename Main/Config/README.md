# 本地配置

构建前将 `IniConfig.example.ini` 复制为 `IniConfig.ini`，然后按需填写 `AiConfig` 中的 `ApiKey`。`IniConfig.ini` 只在本机使用，已被仓库根目录的 `.gitignore` 排除。

PowerShell 示例：

```powershell
Copy-Item Main/Config/IniConfig.example.ini Main/Config/IniConfig.ini
```
