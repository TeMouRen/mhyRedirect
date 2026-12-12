# 客户端 URL 重定向补丁 2.8 源码

此工程为 Windows 2.8 客户端构建单个 `version.dll`，提供 URL 重定向、两组 RSA 公钥替换和可选的 Windows 11 兼容模式。

用 Visual Studio 打开 [redirect28.sln](redirect28.sln)，选择 `Release|x64` 构建。DLL 输出到 `bin/Release-x64/version.dll`，配置和 RSA 回归测试程序位于 `bin/Release-x64/tests/`。

手动准备发布文件时，将 [config.sample.json](config.sample.json) 复制为 `config.json`。将 `parameters.win11_compatibility` 设为 `true` 可启用兼容模式，设为 `false` 时仅启用 URL 重定向和 RSA 公钥替换。

默认规则覆盖不同地区发行版的调度、SDK 和账户相关域名。配置中的非空 `redirect_domains` 会替换默认列表，空数组会重定向白名单以外的请求。各地区客户端的二进制兼容性需分别验证。
