# YS Proxy-Free Patch - 1.6

适用于《原神》国服 Windows 1.6 客户端的进程内 URL 重定向补丁。

该补丁不设置 Windows 系统代理，也不修改 `global-metadata.dat`。`version.dll` 被 `UnityPlayer.dll` 加载后，通过 IL2CPP 导出接口动态定位并 hook：

- `UnityEngine.Networking.UnityWebRequest.set_url`
- `System.Uri..ctor`
- `ZenFulcrum.EmbeddedBrowser.Browser.LoadURL`（存在时启用）

## 使用

将以下文件放到 `YuanShen.exe` 同级目录：

- `version.dll`
- `config.json`

修改 `config.json` 中的目标地址：

```json
{
  "redirect_url": "http://127.0.0.1:21000",
  "enable_console": true,
  "save_log": true,
  "parameters": {
    "redirect_hooks": true
  },
  "whitelist_domains": [
    "autopatchhk.yuanshen.com",
    "autopatchcn.yuanshen.com"
  ]
}
```

配置项：

- `redirect_url`：请求重定向目标，必须包含 `http://` 或 `https://`。
- `enable_console`：是否显示运行控制台。
- `save_log`：是否创建或追加 `redirect16.log`；关闭不会删除已有日志。
- `parameters.redirect_hooks`：是否安装 URL hooks。
- `whitelist_domains`：保持原地址、不参与重定向的域名。
- `redirect_domains`：可选；设置后只重定向列表中的域名。

## 构建

使用 Visual Studio x64 Release 构建 [source/redirect16.sln](source/redirect16.sln)。工程当前使用 `v145`；其他 Visual Studio 版本可在 IDE 中重定目标工具集。

## 校验

发布 DLL 的 MD5 与 SHA256 见 [CHECKSUMS.txt](CHECKSUMS.txt)。该版本已在 1.6 客户端验证 URL 重定向可用。

## 范围

本项目只实现 URL 重定向，不包含 RSA、注册表、安全检查或元数据修改。仅用于离线或私人服务器研究。

## 许可与来源

项目代码按 Apache License 2.0 发布。版本接口转发和工程结构参考 Hk4e-MhypBase；hook 使用 Microsoft Detours 4.0.1。第三方许可见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。