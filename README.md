# YS Proxy-Free Patch - 1.6

适用于《原神》国服 Windows 1.6 客户端的进程内 URL 重定向补丁，并提供可选的 Windows 11 旧客户端兼容后端。

补丁不设置 Windows 系统代理，也不修改 global-metadata.dat。version.dll 被 UnityPlayer.dll 加载后，通过 IL2CPP 导出接口动态定位 URL 方法；Windows 11 兼容开启时，会在同一 DLL 内模拟旧客户端需要的 mhyprot2 服务与设备接口。

## 使用

将以下文件放到 YuanShen.exe 同级目录：

- version.dll
- config.json

配置示例：

~~~json
{
  "redirect_url": "http://127.0.0.1:21000",
  "enable_console": false,
  "save_log": true,
  "parameters": {
    "redirect_hooks": true,
    "win11_compatibility": true
  },
  "whitelist_domains": [
    "autopatchhk.yuanshen.com",
    "autopatchcn.yuanshen.com"
  ]
}
~~~

配置项：

- redirect_url：请求重定向目标，必须包含 http:// 或 https://。
- enable_console：设为 false 时不创建控制台窗口。
- save_log：是否创建或追加 redirect16.log，与控制台开关相互独立。
- parameters.redirect_hooks：是否安装 URL hooks。
- parameters.win11_compatibility：是否启用内置 Windows 11 兼容后端；非 Windows 11 或不需要时保持 false。
- whitelist_domains：保持原地址、不参与重定向的域名。
- redirect_domains：可选；设置后只重定向列表中的域名。

Windows 11 兼容后端已经直接编译进 version.dll，运行时不需要 mhynot2.dll、libwinpthread-1.dll 或单独启动器。

## 构建

使用 Visual Studio x64 Release 构建 [source/redirect16.sln](source/redirect16.sln)。工程使用 C++20、Microsoft Detours 和静态运行库。

## 校验

预编译 DLL 的 MD5 与 SHA256 见 [CHECKSUMS.txt](CHECKSUMS.txt)。

当前版本已验证：

- Windows 11 兼容开关启用与禁用
- 模拟 SCM 服务的创建、打开、启动、停止、删除和句柄关闭
- mhyprot2 设备初始化、错误输入拒绝和关闭后句柄失效
- DLL 仅依赖 Windows 系统库

## 范围

该项目用于离线或私人服务器研究，不包含真实驱动安装、远程进程注入、手动映射、PEB 隐藏或系统服务清理逻辑。

## 许可与来源

项目自有代码按 Apache License 2.0 发布。版本接口转发和工程结构参考 Hk4e-MhypBase；hook 使用 Microsoft Detours 4.0.1；Windows 11 兼容后端基于 [khang06/mhynot2](https://github.com/khang06/mhynot2) 进行裁剪和加固。第三方来源与许可说明见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
