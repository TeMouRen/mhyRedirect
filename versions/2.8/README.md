# 客户端 URL 重定向补丁 2.8

2.8 版构建生成单个 `version.dll`，提供以下功能。

- 按配置重定向 URL，无需设置 Windows 系统代理。
- 替换 2.8 版登录流程使用的两组 RSA 公钥。
- 为旧客户端提供可选的 Windows 11 兼容模式。

## 配置

默认配置取自 `source/config.sample.json`。在生成的 `config.json` 中修改 `redirect_url` 即可指定目标服务器。
将 `parameters.win11_compatibility` 设为 `true` 可启用兼容模式，设为 `false` 时仅启用 URL 重定向和 RSA 公钥替换。

## 构建

在仓库根目录运行 `.\build.ps1 -Version '2.8'`，可在 `dist/2.8/` 找到 `version.dll` 和 `config.json`。

也可用 Visual Studio 打开 [source/redirect28.sln](source/redirect28.sln)，选择 `Release|x64` 构建。DLL 输出到 `source/bin/Release-x64/`，该解决方案同时构建配置和 RSA 回归测试。

## 范围

本项目用于本地或私人服务器研究。

项目自有代码采用 Apache License 2.0。第三方组件及许可证见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
