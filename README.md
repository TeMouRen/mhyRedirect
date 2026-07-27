# 原神国服 4.0 免代理补丁

本分支保存国服 4.0 单 DLL 免代理补丁源码。生成的 `version.dll` 包含：

- URL 重定向 Hook，无需设置 Windows 系统代理；
- 4.0 登录流程的 RSA 公钥替换；
- `version.dll` 系统导出转发；
- 可选控制台与本地日志。

## 配置

发布包中的 `config.json` 默认连接 `http://127.0.0.1:21000`。
修改 `redirect_url` 即可指向目标服务器。`redirect_domains` 为空数组时，
会重定向除白名单、回环地址和目标地址之外的 HTTP/HTTPS 请求。

## 构建

使用 Visual Studio 2022 打开 `source/redirect40.sln`，选择 `Release|x64` 构建。
DLL 输出到 `source/bin/Release-x64/version.dll`，解决方案同时包含配置、RSA
密钥和 4.0 签名定义回归测试。

Release 压缩包仅包含 `version.dll` 与 `config.json`。

## 范围

本项目用于本地或私人服务器研究，不安装内核驱动，也不会设置 Windows
系统代理。项目自有代码采用 Apache License 2.0；第三方组件及许可证见
`THIRD_PARTY_NOTICES.md`。
