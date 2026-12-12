# 客户端 URL 重定向补丁

支持 Windows 客户端 1.6、2.8 和 4.0。补丁在客户端进程内重定向 URL，无需设置 Windows 系统代理。

| 客户端 | 工程和配置说明 |
| --- | --- |
| 1.6 | [versions/1.6](versions/1.6/README.md) |
| 2.8 | [versions/2.8](versions/2.8/README.md) |
| 4.0 | [versions/4.0](versions/4.0/README.md) |

## 构建

安装带有 MSVC v145 和 Windows SDK 的 Visual Studio 或 Build Tools。在仓库根目录用 PowerShell 运行所需版本的命令。

```powershell
.\build.ps1 -Version '1.6'
.\build.ps1 -Version '2.8'
.\build.ps1 -Version '4.0'
.\build.ps1 -Version all
```

脚本使用 `Release|x64`，把 `version.dll` 和该版本的默认 `config.json` 输出到 `dist/<版本>/`。重新构建会刷新这两个文件。在实际使用的配置中修改 `redirect_url` 即可指向目标服务器。

在 Visual Studio 中也可以打开对应版本的 `.sln`，各版本的工程和测试都在自己的 `source/` 下。

## 范围

本项目用于学习研究。项目自有代码采用 Apache License 2.0。第三方组件及许可证见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
