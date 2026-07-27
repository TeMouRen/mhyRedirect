# 原神国服 4.0 免代理补丁源码

该工程生成单个 `version.dll`，当前实现仅包含：

- 4.0 `ReadToEnd` Hook，用于替换 RSA XML 公钥。
- URL 重定向 Hook；不再依赖 IL2CPP 元数据枚举，启动时会校验 `UserAssembly.dll` 对应指令后，直接 Hook `UnityWebRequest.set_url` RVA `0x81D8760` 和 `UnityWebRequest.InternalSetUrl` RVA `0x81D7C40`。
- `version.dll` 系统导出转发。
- 可选控制台和 `redirect40.log` 本地日志。

默认配置为：

```json
{
  "redirect_url": "http://127.0.0.1:21000",
  "enable_console": false,
  "save_log": true,
  "redirect_domains": [],
  "parameters": {
    "rsa_key_patch": true
  }
}
```

补充说明：

- `redirect_url` 必填，必须以 `http://` 或 `https://` 开头。
- `parameters.redirect_hooks` 默认为 `true`；需要时可在 `parameters` 下显式关闭 URL Hook。
- 默认 `redirect_domains` 为空列表，表示除 `whitelist_domains`、重定向目标自身和 loopback 地址外，默认重定向所有 `http/https` 域名。
- 在 `config.json` 中显式写入 `"redirect_domains": []` 也表示保留上述全量重定向行为；写入非空数组时则只重定向这些域名。
- 默认 `whitelist_domains` 为 `autopatchhk.yuanshen.com`、`autopatchcn.yuanshen.com`。
- 默认使用内置 Grasscutter 公钥；游戏目录存在 `PublicKey.txt` 时优先使用该文件，`PrivateKey.txt` 为可选项。
- 补丁只负责本地 Hook、重定向和公钥替换，不包含服务端可用性。

构建方式：

- 使用 Visual Studio 2022 打开 `redirect40.sln`。
- 选择 `Release|x64`，构建 `redirect40`。
- 输出位于 `bin/Release-x64/version.dll`，`config.json` 会复制到同目录。
