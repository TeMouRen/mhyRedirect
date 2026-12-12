# 客户端 URL 重定向补丁 1.6

适用于 Windows 1.6 客户端，提供进程内 URL 重定向和可选的 Windows 11 兼容模式。

`version.dll` 通过 IL2CPP 导出接口动态定位 URL 方法。启用 Windows 11 兼容模式后，同一个 DLL 会模拟旧客户端所需的服务与设备接口。

## 使用

将以下文件放到客户端主程序所在目录。

- version.dll
- config.json

配置示例：

~~~json
{
  "redirect_url": "http://127.0.0.1:21000",
  "enable_console": false,
  "save_log": true,
  "parameters": {
    "win11_compatibility": true
  }
}
~~~

配置项：

- redirect_url：请求重定向目标，必须包含 http:// 或 https://。
- enable_console：设为 false 时不创建控制台窗口。
- save_log：是否创建或追加 redirect16.log，与控制台开关相互独立。
- parameters.redirect_hooks：高级开关；省略时默认安装 URL hooks。
- parameters.win11_compatibility：是否启用内置 Windows 11 兼容后端；非 Windows 11 或不需要时保持 false。
- whitelist_domains：可选。省略时使用内置的客户端更新域名白名单。
- redirect_domains：可选；设置后只重定向列表中的域名。

Windows 11 兼容功能由 `version.dll` 提供。

## 构建

使用 Visual Studio x64 Release 构建 [source/redirect16.sln](source/redirect16.sln)。工程使用 C++20、Microsoft Detours 和静态运行库。

## 校验

当前版本已验证：

- Windows 11 兼容开关启用与禁用
- 模拟 SCM 服务的创建、打开、启动、停止、删除和句柄关闭
- 设备接口初始化、错误输入拒绝和关闭后句柄失效
- DLL 仅依赖 Windows 系统库

## 范围

该项目用于学习研究，不包含真实驱动安装、远程进程注入、手动映射、PEB 隐藏或系统服务清理逻辑。

## 许可与来源

项目自有代码按 Apache License 2.0 发布。第三方组件、上游来源和许可见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
