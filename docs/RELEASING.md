# 🚀 发布流程（Release）

> 本文从 `README.md` 的「发布流程」一节拆分而来，面向维护者。
> 使用者请阅读 [README.md](../README.md)；发布前请先确认 `check.yml` 全部通过。

本项目通过 **打 tag 触发 `build.yml`** 自动构建全部平台并发布 GitHub Release；Windows 产物也可在本机用 MSVC 直接构建交付。
发布前请先确认 `check.yml`（含 `--invalidcheck` 与 `tests/check_localization.js`）全部通过，避免发布失效映射。

## 产物清单

| 产物文件 | 平台 | 构建方式 |
| --- | --- | --- |
| `GitHubDesktop2Chinese.exe` | Windows x64 | `build.yml` 的 `build` 任务，或本机 MSVC |
| `GitHubDesktop2Chinese_x86.exe` | Windows x86 | 同上（`-A Win32`） |
| `GitHubDesktop2Chinese_macos_arm64` | macOS Apple Silicon | `build.yml` 的 `build-macos`（macos-latest 原生构建） |
| `GitHubDesktop2Chinese_macos_x64` | macOS Intel | `build.yml` 的 `build-macos`（macos-latest 上交叉编译，见下文说明） |
| `GitHubDesktop2Chinese_linux_x64` | Linux x86_64 | `build.yml` 的 `build-linux`（ubuntu-latest） |
| `GitHubDesktop2Chinese_linux_arm64` | Linux AArch64 | `build.yml` 的 `build-linux`（ubuntu-24.04-arm 原生构建） |
| `json/localization.json` | 映射文件 | 随 Release 一并发布 |

## 方式一：打 tag 触发 CI（推荐，出全平台）

```bash
# 1. 确认工作区干净且 check 已通过
git status --short

# 2. 打上版本 tag（build.yml 只在 push tag 时触发发布）
git tag v1.3.0
git push origin v1.3.0
```

CI 流程（`build.yml`）会依次完成：

1. **Windows**：CMake 构建 x64 与 x86（`-A x64` / `-A Win32`），产物重命名 `GitHubDesktop2Chinese_x86.exe`
2. **macOS**：`macos-latest`（Apple Silicon）原生构建 arm64；x64 通过
   `CMAKE_OSX_ARCHITECTURES=x86_64` 在同一 runner 上交叉编译（Intel 版 OpenSSL 3.0.22
   亦从源码交叉编译，因 runner 镜像无 Intel Homebrew 前缀）。跑 `platform_logic_tests`
   （仅原生构建，交叉编译产物无法在本机执行），按架构加 `_macos_arm64` / `_macos_x64` 后缀
3. **Linux**：矩阵 `ubuntu-latest`（x64）/ `ubuntu-24.04-arm`（arm64）+ 系统 `libssl-dev` 构建，跑 `platform_logic_tests`，分别加 `_linux_x64` / `_linux_arm64` 后缀
4. **发布**：`publish_release` 任务汇总全部产物 + `json/localization.json`，用 `ReleaseBody.md` 作为 Release 说明创建 GitHub Release（tag 含 `beta` 时自动标记为预发布）

> [!note]
> tag 名含 `beta` 时 Release 会自动标记为预发布（`isPrerelease`）。

## 方式二：本机构建 Windows 产物（MSVC，无 CMake）

本机没有 cmake/ninja 时，可直接用 VS 自带的 `cl.exe` 复刻 `CMakeLists.txt` 的参数构建：

```bash
# 前置：CLI11 单头文件与 openssl 预编译库（放到临时目录）
curl -L -o CLI/CLI.hpp https://github.com/CLIUtils/CLI11/releases/download/v2.4.1/CLI11.hpp
# Windows 预编译库来自 cngege.github.io 的 v0.1-beta.1 release：
#   x64:  libssl.lib / libcrypto.lib
#   x86:  libssl_x86.lib / libcrypto_x86.lib

# x64
cl.exe -nologo -std:c++20 -EHsc -O2 -utf-8 "-DFILEVERSION=\"1.3.0\"" \
  -I. -ICLI -IUtils -Iinclude \
  GitHubDesktop2Chinese.cpp libssl.lib libcrypto.lib -Fe:GitHubDesktop2Chinese_x64.exe

# x86（用 Hostx64/x86 交叉编译）
cl.exe -nologo -std:c++20 -EHsc -O2 -utf-8 "-DFILEVERSION=\"1.3.0\"" \
  -I. -ICLI -IUtils -Iinclude \
  GitHubDesktop2Chinese.cpp libssl_x86.lib libcrypto_x86.lib -Fe:GitHubDesktop2Chinese_x86.exe
```

需要在 VS 开发者命令行中执行：用 VS 自带的 `vcvarsall.bat x64` / `vcvarsall.bat x86`
初始化对应架构的 `INCLUDE`/`LIB`/`PATH`（x86 走 Hostx64/x86 交叉编译器）。
若已装 CMake + Ninja，更推荐直接使用 `CMakePresets.json` 的 `x64-release` / `x86-release` 预设构建。

## 版本号约定

- 源码默认 `FILE_VERSION` 为 `0.0.0-Dev.0`，发布时通过 CMake 参数 `-DFILE_VERSION=<tag>` 注入（`build.yml` 已自动从 tag 名读取；
  手动触发的 `build-unix.yml` 没有 tag，用 `file_version` 输入项填本次要发的版本号，别留默认值）
- 程序运行时会打印 `程序架构 / 版本`（搜索 `程序架构：-` 那条 `spdlog::info`），版本号错会导致 json 的 `minversion` 校验告警
- Release 说明维护在 `ReleaseBody.md`：该文件是**下一次发布的正文**（`build.yml` 直接以 `bodyFile: "ReleaseBody.md"` 整份提交），
  不是累积的更新日志；发布前在文件顶部新增本次版本的 `### <版本号> 更新内容` 小节，并在发版后删掉上一版的小节
  （用户可见的行为变更写进 `#### ⚠️ 升级前必读（行为变更）`，脚本调用方关心的退出码 / 参数语义变化务必写明）。
- 版本分级（`X.Y.Z`），按**变更性质与兼容性影响**判定，不以时间间隔或提交数量为依据：
  - `X`（MAJOR）：移除或改变现有命令行参数、映射文件结构不兼容、导致旧版本无法继续使用
  - `Y`（MINOR）：新增运行平台 / 发布产物、新增命令行参数、默认安全行为收紧等向后兼容的功能扩展
  - `Z`（PATCH）：问题修复、翻译映射数据更新、文档与 CI 维护
  - 例外：默认安全行为**放宽**（如关闭 HTTPS 证书校验）属于行为变更，按 `Y` 发布并在 Release 说明中显著标注
- 映射文件的 `version` 仅作格式标记，加载器只读取 `minversion` / `select` / `tip`；新增字段若不影响旧加载器解析，无需提高 `minversion`
- tag 名含 `beta` 时由 `build.yml` 自动标记为预发布

## 发布后的校验

- 从 Release 下载对应平台产物，运行 `--version` 类命令或直接双击运行确认架构与版本号正确
- 用 `tests/check_localization.js` 对 Release 附带的 `localization.json` 做一次失效项复核
- Windows 若提示缺失 `MSVCP140_ATOMIC_WAIT.dll`，安装 [VC++ 运行库](https://learn.microsoft.com/zh-cn/cpp/windows/latest-supported-vc-redist?view=msvc-170)（用户侧解决方法见 [README 的「其他」一节](../README.md#其他)）
