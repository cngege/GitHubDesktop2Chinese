## 变更背景

自 v1.2.4（2026-03-29）发布后，main 上已通过 PR #48 合入 macOS/Linux 跨平台适配，并累计 33 个提交（其中 28 个仅更新 `json/localization.json` 翻译映射，适配 GitHub Desktop 3.5.11～3.6.10）。这些改动已在 `upstream/main`（`710d02a`）中，**不在本 PR 范围内**。

发布前仍存在几处未收口：`ReleaseBody.md` 的更新日志停留在 1.2.x；`README.md` 缺版本分级规则，且第 271 行引用了不存在的 `dist/build/README.md`；`dist/` 中残留上一版 CI 产物副本与临时脚本；本地两个 Windows exe 的 `FILE_VERSION` 注入值与目标版本不一致。

收口之后又对源码与配置做了一次全面审计，发现 6 项需要修复的正确性/安全性/可维护性问题（自更新可能取到其它平台二进制、单条非法正则会中断整轮汉化并写回半成品、构建期下载未启用证书校验、arm64 被标记为 x64、头文件依赖缺失与编译告警、CI 配置存在占位与死注释），并需要在真实 Linux/macOS 环境验证跨平台构建。

本 PR 现含 **9 个提交、31 个文件（+1159 / −1462 行，二进制另计）**：

| 提交        | 内容                                                                      |
| --------- | ----------------------------------------------------------------------- |
| `b6144eb` | 发布前收口：更新日志、版本分级规则、产物重编译、陈旧文件清理                                          |
| `ca82d1d` | 审计修复与跨平台构建验证：6 项审计问题修复 + 预览版特性防护补测 + macOS/Linux 编译阻塞修复 + CI 加固 + 产物补齐  |
| `346a642` | 将 Linux/macOS 构建验证工作流常驻 main                                            |
| `32a07fa` | 后续加固：OpenSSL 哈希固定、原子写入、自更新摘要校验、命名空间迁移、映射去重、Linux arm64 产物、版本号统一为 v1.3.0 |
| `20aa74a` | build-unix.yml 版本统一 v1.3.0 并将产物回写 ci-bin 分支                              |
| `b680e80` | dist 所有平台二进制版本串统一为 v1.3.0                                            |
| `933b5b3` | build.yml 增加 Linux arm64 构建并为每个产物生成 `.sha256` 摘要（v1.3.0 自更新 SHA-256 校验生效） |
| `09e92a5` | docs：对齐 README/ReleaseBody 与 6 平台构建及自更新默认 SHA-256 校验                       |
| `b1a0921` | docs：修正自更新注释中的平台数量（5 → 6）                                            |

## 主要修改点

### 一、发布前收口（`b6144eb`）

1. **`ReleaseBody.md`**：新增「1.3.0 更新内容」章节 —— 新增功能 5 条（macOS/Linux 平台、跨平台安装发现与系统代理、`--insecure-tls`、回归测试与失效项复核脚本、映射数据适配）；「修复与加固」与「⚠️ 升级前必读」两节在本 PR 后续提交中持续扩充，**最终分别为 18 条与 8 条**（见「九」）。原有 1.2.x 日志、程序说明、macOS/Linux 程序说明逐字保留。
2. **`README.md`**：
   - 失效引用 `dist/build/README.md` 改为 `vcvarsall.bat x64/x86` 环境初始化 + `CMakePresets.json` 的 `x64-release`/`x86-release` 预设说明；
   - 「版本号约定」补 `X.Y.Z` 分级标准（按变更性质与兼容性影响判定，不以时间间隔或提交数量为依据）、映射文件 `version` 仅作格式标记且加载器只读取 `minversion`/`select`/`tip` 的说明、`beta` 自动预发布规则；原有三条约定保留。
3. **`dist/` 产物**：以 `-DFILE_VERSION=v1.3.0` 重新编译 `dist/GitHubDesktop2Chinese_x64.exe` 与 `dist/GitHubDesktop2Chinese_x86.exe`（该产物在 `ca82d1d` 中又按最终源码重编译一次，最终尺寸见「七、产物」）。
4. **清理陈旧与临时内容**：删除 `dist/README.md`、`dist/ci/` 下 5 个跨平台二进制副本、`dist/localization.json`、`tmp/peinfo.py`（临时 PE 头检查脚本）。`build.yml` 的 Release 附件列表指向 `./build/...` 与 `./json/localization.json`，不依赖这些 `dist/` 文件，故不影响 CI 出包。

### 二、审计修复（`ca82d1d`）—— 6 项问题逐条

| # | 优先级 | 问题                                                                                                                                                                        | 修复                                                                                           |
| - | --- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------- |
| 1 | P0  | 自更新固定读取 `assets[0]`；v1.3.0 起单个 Release 含 6 个平台产物，可能下载并执行其它平台的二进制                                                                                                          | 按平台/架构产物名精确匹配（`kSelfAssetName`），找不到当前平台产物则跳过更新并告警                                            |
| 2 | P0  | 映射文件中一条非法正则抛 `regex_error` 会跳出整轮替换，并把「只翻译一半」的内容写回 `main.js`/`renderer.js`；`--invalidcheck` 也会漏检其后所有条目                                                                     | 逐条构造正则并隔离单条失败（`make_regex`）；异常时保持原文件不变、返回失败且不写回；`--invalidcheck` 不再漏检后续条目                    |
| 3 | P1  | 构建期下载 Windows OpenSSL 预编译 `.lib` 未启用证书校验、无哈希，直接链接进最终 exe（供应链风险）                                                                                                           | `file(DOWNLOAD ...)` 增加 `TLS_VERIFY ON`；固定哈希仍为后续项                                            |
| 4 | P1  | macOS/Linux 的 arm64 分支同样定义 `CURRENT_PLATFORM_ISX64`，程序运行时打印「x64」                                                                                                          | CMake 新增 `CURRENT_PLATFORM_ISARM64`，运行期 `arch_str` 同步支持 arm64                                |
| 5 | P2  | `utils.hpp` 缺 `<format>/<stdexcept>/<utility>`；`Version.hpp` 成员初始化顺序告警、`isdigit(char)` 对非 ASCII 为 UB；`WINHTTP_CURRENT_USER_IE_PROXY_CONFIG` 初始化告警；`re.code()` 触发 fmt 弃用告警 | 补齐头文件依赖；`{}` 初始化；修初始化列表顺序；4 处 `isdigit` 改 `unsigned char` 安全转型；`re.code()` 转 `int`           |
| 6 | P2  | `check.yml` 含占位注释和整段注释掉的死步骤；`.gitignore` 缺 CI 构建目录与自更新临时文件                                                                                                                | 清理占位/死注释；`.gitignore` 新增 `/build/`、`/build32/`、`*.new`、`*.update.sh`、`.DS_Store`、`Thumbs.db` |

### 三、预览版特性 / 菜单项防护（`ca82d1d`，#48/#49 残留场景）

> `Utils/localization_text.hpp`（+68 行）与 `tests/test_platform_logic.cpp`（+61 / −1 行）的改动，是本次 PR 中**唯一一处功能性新增逻辑**，不属于「审计修复」6 项，单独列出。

1. **loader 侧无条件禁用危险规则**（`Utils/localization_text.hpp`）：
   - 新增 `is_unsafe_feature_rule(pattern, replacement)`：匹配串或替换串命中 `GITHUB_DESKTOP_PREVIEW_FEATURES`，或替换串含未完成菜单 id `open-in-copilot-app` 时判定为危险规则；
   - 新增 `select_rules_all_blocked(rules)`：判定某条 select 的有效替换规则是否**全部**被禁用，是则整条跳过（既不弹确认提示也不写入）；只要存在一条可用规则就保持原有询问与替换流程；空规则（`["",""]`）不参与判定，避免改变历史 json 的既有行为；
   - 判定**不依赖 `enable` 值、不依赖映射文件版本、不依赖资源文件里是否有匹配关键字** —— 手动把 `enable` 改回 `true`、或使用很老的本地 json（v1.2.4 及更早）时仍会被拦截；
   - 仅匹配串、没有替换串的畸形规则不算「被禁用」，交由 loader 逐条过滤（越界访问已防护），既不会写入也不会崩。
   - 背景：3.6.10 起该预览开关会让主进程暴露未完成菜单项（如 `open-in-copilot-app`），renderer 的 `fatal-error.ts` 遇到未知菜单 id 会直接崩溃。
2. **配套回归用例**（`tests/test_platform_logic.cpp`）：新增 `test_unsafe_feature_rule()`，覆盖 v1.2.4 老 json 的 main.js / renderer.js 两条预览规则、手动 `enable:true` 场景、注入未完成菜单 id、仅匹配串含预览开关，以及「普通翻译规则 / minifier 别名规则 / 空规则 / 仅含 `preview` 单词不误判」「混合含一条可用规则时不整条跳过」「空 select 条目保持原行为」等不误伤断言。

### 四、跨平台编译修复（`ca82d1d`）—— 解除 macOS/Linux 构建阻塞

> 本次为验证跨平台构建，在 `1012905` fork 上触发 CI 时实际暴露并修复了以下 3 处编译/运行期问题；这些是上游 `main` 上同样存在、但从未被 CI 覆盖到的。

1. **移除废弃 `<codecvt>` / `std::wstring_convert`**：AppleClang 无该头，macOS 构建直接失败。
2. **`Utils/utils.hpp` 的 `WriteFile` 重载统一为 `const std::string&`**：libc++ 下 `fs::path` 可隐式转 `std::string`，`WriteFile(fs::path, std::string)` 会命中两个重载而判为二义，macOS 编译失败。
3. **`test_platform_logic` 在 macOS/Linux 不再链接 OpenSSL**（`CMakeLists.txt`）：该测试目标本不需要第三方库，误链后导致 CTest 运行时 `dyld` 加载失败。

### 五、构建 / CI / 工程化（`ca82d1d`、`346a642`）

1. **CI action 固定 SHA**：`build.yml`（13 处）、`check.yml`（1 处）第三方 action 由可变 tag 固定到完整 commit SHA，并保留 `# v4` / `# v1.0.2` 注释便于识别版本。
2. **新增 `.github/workflows/build-unix.yml`**（`346a642`）：常驻 main，手动 `workflow_dispatch` 触发，构建并上传 Linux x64 / Linux arm64 / macOS x64 / macOS arm64 产物（Linux 侧在 `32a07fa` 改为矩阵，见「八.7」）；保留 `set -o pipefail` 与错误转 `::error::` annotations（默认 Actions shell 缺 `pipefail` 会吞掉真实错误）、macOS 二进制按名定位（落点不确定）。不构建 Windows、不创建 Release。
3. **`tests/check_localization.js` 新增可选 `--dev`**：额外校验 `main_dev` / `renderer_dev`；默认输出与退出码不变，CI 现有行为不受影响。
4. **`.gitattributes` 精简**：由 64 行 VS 模板注释精简为 18 行，保留 `* text=auto`，显式声明 `*.exe/lib/png/jpg/gif/ico/pdf binary` 保护随仓库分发的二进制。

### 六、文档 / 资源整理（`ca82d1d`）

1. **`json/关于一些注意事项.txt` → `json/localization_notes.md`**：与 `localization.json` / `check_localization.js` 的 snake_case 命名统一；转为 Markdown（新增标题、说明、正则符号代码围栏），原有 31 行内容逐行完整保留；README 引用同步更新。
2. **`openssl-proj/include/openssl/ecdsa.h` 转发去重**：该文件与 `ecdh.h` 字节完全相同且全仓无独立引用，改为转发 `#include <openssl/ecdh.h>` 并保留 License 头；两个 include 路径均保留，不破坏依赖。
3. **README 新增「项目目录结构」章节**，`ReleaseBody.md` 补充本次修复与行为变更说明。

### 七、产物（`ca82d1d`）

1. **`dist/` 收录 4 个跨平台二进制**，均由 CI 构建并经 magic bytes + 架构字段校验：
   - `GitHubDesktop2Chinese_linux_x64`（ELF，`e_machine=3e00` x86-64，1,865,936 B，新增）
   - `GitHubDesktop2Chinese_linux_arm64`（ELF，`e_machine=b700` AArch64，1,594,872 B，**新增**）
   - `GitHubDesktop2Chinese_macos_x64`（Mach-O `cputype=x86_64`，5,605,736 B，由 `dist/ci/` 同名副本重命名并替换为本次构建产物）
   - `GitHubDesktop2Chinese_macos_arm64`（Mach-O `cputype=arm64`，1,478,568 B，新增）
     **与上一版描述不同：本次已把 Linux/macOS 产物重新纳入仓库内 `dist/`，不再完全依赖 CI job 附件。**
2. **Windows `dist/GitHubDesktop2Chinese_x64.exe` / `dist/GitHubDesktop2Chinese_x86.exe` 用最终源码重编译**（5,475,328 / 3,658,752 B），与本次源码同步。6 个平台二进制的版本串现已全部统一为 `v1.3.0`。

### 八、后续加固（`32a07fa`）

1. **构建期固定 OpenSSL 预编译库 SHA256**（`CMakeLists.txt`）：预编译库会直接链接进最终 exe，TLS 证书校验只能防中间人替换，防不住上游产物本身被替换或本地缓存被篡改。现固定 4 个 `.lib` 的 SHA256 期望值，**下载后与复用本地已有文件时都校验**，不一致直接中止配置并给出可操作提示（删除重下 / 同步期望值）。期望值取自 `cngege/cngege.github.io` 的 v0.1-beta.1 产物，已重新下载并逐字节比对确认。
2. **汉化结果改为原子写入**（`Utils/utils.hpp`）：先写同目录临时文件（文件名带进程号 + 序号），成功后原子替换目标。原实现直接 `CREATE_ALWAYS` / `ofstream` 截断目标，进程中断即留下残缺内容 —— 这也与错误提示「该文件保持原样」原本名不副实的问题对齐。Windows 用 `MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)`，POSIX 用 `rename(2)`；目标已有文件时把原有权限带到临时文件，替换后权限不变。
3. **自更新下载后校验 SHA-256**（`Utils/utils.hpp` + `GitHubDesktop2Chinese.cpp`）：发布端在 Release 中提供与产物同名的 `<产物名>.sha256` 附属文件时自动下载并比对，不符即删除临时文件且**不执行**该二进制；未提供时保持原有「仅大小校验」行为并给出告警。
4. **新增 `Utils/sha256.hpp`**：自包含的 SHA-256 实现（FIPS 180-4）。不使用 OpenSSL 的 `SHA256_Init/Update/Final` —— 该组接口在 OpenSSL 3.x 已弃用，而 Windows 预编译库与 macOS/Linux 系统库的 OpenSSL 版本并不一致；自带实现保证三端行为一致且无弃用告警。
5. **`std::Version` 迁出 `namespace std`**（`include/VersionParse/Version.hpp`）：向标准命名空间注入自定义类型属未定义行为。现迁入 `version_parse::Version`，全部调用点（主程序 10 处、测试 10 处）同步更新；命令行与外部行为不变。
6. **映射文件清理 6 条永不生效的重复条目**（`json/localization.json`，renderer 段 911 → 905）：同一模式重复出现时，靠前的一条已被 `regex_replace` 全局替换，靠后的一条永远匹配不到。已逐条判定并删除（`"Do not show this message again"` 清空条、`Force push`、`label:"Checkout commit"`、`"Successfully reordered "`、`" Resolve with Copilot"`、`"Resolve all changes before continuing"`），**汉化输出逐字节不变**。`main` / `renderer` 段现已无重复模式。
7. **新增 Linux arm64 产物与 CI 作业**（`build-unix.yml`）：Linux 侧改为矩阵，x64 跑 `ubuntu-latest`、arm64 跑原生 `ubuntu-24.04-arm`；此前 Linux arm64 无对应 CI 产物、自更新会安全跳过。
8. **版本号统一为 v1.3.0**：`build-unix.yml` 的 `FILE_VERSION` 由 `1.3.0-ci-unix` 改为 `v1.3.0`，4 个非 Windows 产物全部重新构建，`dist/` 中 6 个平台二进制版本串现已统一为 `v1.3.0`（与发布流程 build.yml 从 tag 取版本默认保留 v 前缀一致）。
9. **README 补充**：产物清单更新为 6 个平台二进制；新增「CI 第三方 action 固定 SHA 后的升级流程」说明（如何用 `git ls-remote` + GitHub API 取 tag 对应的 commit 并确认 `object.type` 为 `commit`）。

### 九、发布前产物与文档收尾（`20aa74a` / `b680e80` / `933b5b3` / `09e92a5` / `b1a0921`）

1. **`build-unix.yml` 版本统一并回写 ci-bin 分支（`20aa74a`）**：`FILE_VERSION` 由 `1.3.0-ci-unix` 改为 `v1.3.0`；手动触发的产物同时回写 `ci-bin` 分支，便于在不创建 Release 的情况下获取最新跨平台构建。
2. **`dist/` 所有平台二进制版本串统一为 v1.3.0（`b680e80`）**：Windows x64 / x86、Linux x64 / arm64、macOS x64 / arm64 共 6 个二进制版本串现已全部统一为 `v1.3.0`。
3. **`build.yml` 增加 Linux arm64 构建并为每个产物生成 `.sha256` 摘要（`933b5b3`）**：Linux 改为矩阵（`ubuntu-latest` x64 / `ubuntu-24.04-arm` arm64）；`publish_release` 任务为每个产物写出 `<产物名>.sha256`（由 `sha256sum` / `Get-FileHash` 生成），使自更新 SHA-256 校验**默认生效**（详见「潜在风险与后续事项」）。
4. **文档对齐（`09e92a5`）**：README 第 143 行「5 个平台」更正为「6 个平台」，产物清单表补 `GitHubDesktop2Chinese_linux_arm64`，CI 流程补充 Linux 矩阵；ReleaseBody 三处「5 个平台二进制」更正为「6 个」，并在「升级前必读」明确 v1.3.0 起随附 `.sha256`、自更新默认 SHA-256 校验。
5. **注释一致性修正（`b1a0921`）**：`GitHubDesktop2Chinese.cpp` 自更新处的注释仍写「一次 Release 会同时附带 5 个平台的可执行文件」，与 v1.3.0 实际的 6 个平台不一致，已更正为 6。此为纯注释改动，行为不变。

## 影响范围

- **代码与配置**：`GitHubDesktop2Chinese.cpp`（自更新、汉化主逻辑、危险规则拦截调用点）、`Utils/utils.hpp`（原子写入、自更新摘要校验）、`Utils/sha256.hpp`（新增）、`Utils/localization_text.hpp`（预览版特性防护）、`include/VersionParse/Version.hpp`（`version_parse::Version`）、`CMakeLists.txt`（OpenSSL 哈希固定）、`.github/workflows/*.yml`、`tests/*`、`.gitattributes`、`.gitignore`、`README.md`、`ReleaseBody.md`、`json/localization.json` 与 `json/localization_notes.md`、`openssl-proj/include/openssl/ecdsa.h`。
- **命令行接口**：全部保留，未移除任何参数；`--insecure-tls`、`--rollback`、`--invalidcheck`、`dev` 等行为与文档一致。
- **外部行为变更**（有意，已在 `ReleaseBody.md` 标注）：默认开启 HTTPS 证书校验、写入失败改为非零退出码、自更新按平台产物名匹配、自更新可选 SHA-256 校验、汉化结果改为原子替换（目标只读/被占用时写入失败并保留原文件）、`--rollback` 不再依赖 `localization.json` 与更新检查、loader 无条件跳过预览版特性/未完成菜单项规则。
- **运行时影响**：两个 Windows exe 除版本注入值与链接元数据外行为不变；Linux/macOS 产物为本次 CI 构建，仓库内此前无对应副本（`dist/ci/` 的旧副本已在 `b6144eb` 删除）。
- **`ReleaseBody.md` 是 `build.yml` 的 `bodyFile`**，合入后打 tag 会直接作为 Release 正文。
- **CI 工作流构成**：现为 3 个 —— `build.yml`（tag → 全 6 平台产物 + 创建 Release + 生成 `.sha256`）、`check.yml`（PR 校验）、`build-unix.yml`（手动 → Linux/macOS，产物回写 ci-bin 分支）。
- `out/`（构建缓存，已被 `.gitignore` 排除）与 `.workbuddy/`（本地工作数据）均未提交。

## 验证方式与结果

- **本地构建（Windows）**：MSVC x64 / x86 全量编译链接成功（退出码 0），`ctest` 1/1 通过（含新增 `test_unsafe_feature_rule`）；MinGW 下 `test_platform_logic` 目标编译与 `ctest` 通过（本轮复核：`cmake --build` + `ctest -R platform_logic_tests` → `1/1 Passed`）；`g++ -std=c++20 -fsyntax-only` 主翻译单元 0 error。
- **跨平台 CI（fork `1012905`）**：`build-unix.yml` 共 8 轮手动触发记录，其中 5 轮失败（构建期问题，定位后修复）、3 轮成功：
  - 失败轮次：`43101218380`、`43102227783`、`43102966228`、`43103241674`；
  - 成功轮次：`43104126592`、`43105688462`、`43110252171`（均在 `ci-unix-build` 验证分支上）、`43125581979`（**main 分支，head `20aa74a`，PR #50 关联运行**）。
  - 最新一轮 `43125581979` 覆盖 **Linux x64 / Linux arm64 / macOS x64 / macOS arm64 四个 job 全部 success**，产物 artifact 上传与 ci-bin 分支回写均成功。
  - **CTest 覆盖需注意区分**：`build-unix.yml` 的 Linux 两个 job 含 `Run platform logic tests` 步骤且 success；其 macOS job **不含** CTest 步骤（macOS x64 为交叉编译产物，本机无法执行）。macOS 上的 CTest 覆盖来自 `build.yml` 的 `build-macos` job，且仅在原生架构（非交叉编译）时执行 —— 交叉编译的 macOS x64 该步骤为 `skipped`。故 macOS arm64 的 CTest 已在 `43110252171`（`ci-unix-build` 旧工作流）验证通过，macOS x64 至今未在本机执行过 CTest。
- **SHA-256 实现校验**：`tests/test_platform_logic.cpp` 新增自检用例（空串、`abc`、448bit 标准向量、100 万个 `a`、分块喂入一致性、校验和文本解析），CI 多平台均跑；另与系统 `sha256sum` 在 300KB / 1MB 随机数据上逐字节比对一致（本轮复核：自实现输出 `e5e7a1bd…` / `55220902…`，与 `sha256sum` 完全相同）。
- **OpenSSL 哈希校验**：正向 —— 配置阶段实际输出 `SHA256 OK: libssl.lib` / `SHA256 OK: libcrypto.lib`（本轮复核，见配置日志）；反向 —— 临时把期望值改错后配置以退出码 1 中止并给出可操作提示，随后已还原。本轮另核对：`openssl-proj/lib/` 下 4 个 `.lib` 的实测 SHA256 与 `CMakeLists.txt` 中 `OPENSSL_EXPECTED_SHA256_*` 期望值**逐一吻合**，且文件大小（45,769,928 / 39,186,182 / 9,239,138 / 8,716,464 B）与上游 `v0.1-beta.1` Release 资产登记的大小一致。
- **原子写入**：用真实 exe 在夹具目录验证 —— 成功路径内容正确替换且无 `.tmp-*` 残留；失败路径（目标置只读）报「替换目标文件…错误码 5」并保留原文件内容不变、退出码 2、无临时文件残留。
- **映射去重等价性**：`main` / `renderer` 段重复模式归零（本轮复核：main 114 条、renderer 905 条，重复均为 0）；并以新旧两版 json 对 6 个样本串分别跑完整替换链，输出**逐字节一致**，确认删除的 6 条均为「同模式重复、靠前一条已全局替换」的永不可达条目。
- **上游 PR CI（`check.yml`）**：本 PR head 在 `cngege` 上的 `Configuration_Environment` 检查 **success**，全部步骤通过 —— 下载 GitHub Desktop 官方包并解包 → 用发布版 `GitHubDesktop2Chinese.exe` 跑 `--invalidcheck` → 用 `tests/check_localization.js` 对**真实 3.6.x 资源目录**复核映射文件（step 9、10 均 success，即失效项为 0）。
  - 对应 run：`43155412515`（head `09e92a5`，success，step 9/10 均 success）；更早的 `43107403837`（head `346a642`，success）。
- **功能冒烟**：
  - `--invalidcheck` 注入坏正则 → 打印「正则表达式无效, 已跳过该条」后**继续**检出后续失效项，退出码 2，夹具文件未被改写；
  - `--rollback` 从 `.bak` 还原 main.js / renderer.js 成功，退出码 0；
  - 新编译 exe 运行 `--help` 正常输出，退出码 0；实跑打印 `程序架构：x64 / x86  版本: 1.3.0 - Release`。
- **静态检查**：`node --check tests/check_localization.js`、`JSON.parse(json/localization.json)`、`npx js-yaml` 解析三个工作流、`cmake --list-presets`、`git diff --check` 均通过（本轮复核前两项）。
- **`check_localization.js` `--dev` 行为**：默认模式 `失效项总数: 0` / 退出 0；加 `--dev` 后检出 2 条 dev 段失效项 / 退出 1。
- **产物格式校验**：4 个跨平台二进制 magic bytes 分别为 ELF（`7f 45 4c 46`）与 Mach-O 64-bit（`cf fa ed fe`）。本轮另核对架构字段：Linux x64 `e_machine=3e00`、Linux arm64 `e_machine=b700`、macOS x64 `cputype=0x01000007`、macOS arm64 `cputype=0x0100000c`，与文件名声明一致。
- **产物版本串**：6 个平台二进制逐一检索，均含 `v1.3.0` 且无残留 `1.3.0-ci-unix`。
- **映射文件结构**：顶层字段、`main`/`renderer`/`*_dev` 各段条目数、正则可编译性、替换串 `$` 转义均已扫描，无非法正则、无未转义 `$`。

## 潜在风险与后续事项

- **二进制改动无法逐行审阅**：`dist/*` 在 PR diff 中仅显示 `Bin`（其中 `dist/ci/GitHubDesktop2Chinese_macos_x64 → dist/GitHubDesktop2Chinese_macos_x64` 显示为 R057 重命名），建议按本地重新构建或 SHA256 核对；每次链接的 PE 时间戳/PDB GUID 不同，与历史产物相差约 24 字节属正常现象。
- **Linux/macOS 产物未经实机验证**：4 个非 Windows 二进制由 CI 构建，但本机为 Windows，未在对应平台实跑过完整汉化流程，发布前建议在 Linux / macOS 上各跑一遍（`chmod +x` → 正常汉化 → `--rollback` 还原）。其中 macOS x64 因为交叉编译产物，CTest 亦从未在本机执行过，风险相对更高。
- **行为变更需回归**：默认开启 HTTPS 证书校验、写入失败改为非零退出码、自更新按平台匹配，已在 ReleaseBody 标注，但依赖旧退出码或处于企业代理环境的脚本调用方需确认。
- **接口/数据层面未改动项**（涉及兼容或需人工核对，故本次保留）：`std::wstring_convert` 的替代实现（本次已随 codecvt 一并移除）、映射文件 `main_dev` / `renderer_dev` 段目前仍全是 `["", "\"\""]` 空占位条目（loader 与校验脚本均已跳过空规则，不影响行为；是否清理待定）。
- **CI action 固定 SHA 后**：升级 action 需同步替换 SHA 与注释版本号；`build-unix.yml` 为手动触发，未接入 tag/Release 流程（避免每次 push 自动跑 macOS 构建）。
- **自更新 SHA-256 校验已生效（见九.3）**：`build.yml` 现为每个产物生成并随 Release 发布 `<产物名>.sha256`，v1.3.0 起自更新默认做 SHA-256 校验；未提供该文件时回退为仅校验文件大小。发布流程无需再手动上传 `.sha256`。
- **OpenSSL 哈希期望值需随上游产物更新**：若 `cngege/cngege.github.io` 的预编译库被替换，配置会因哈希不符而中止，需同步更新 `CMakeLists.txt` 中的 `OPENSSL_EXPECTED_SHA256_*` 期望值。
- **后续**：打 tag 触发 `build.yml` 生成全 6 平台产物 + 各自 `.sha256` 并创建 Release；确认 6 个平台二进制 + 各自 `.sha256` 齐全（含 `build.yml` 新增的 Linux arm64 作业需在打 tag 后由 `build.yml` 实际跑通验证）；PR 合入后确认 `check.yml`（`--invalidcheck` + `tests/check_localization.js`）通过。

> **仍待补充**：macOS / Linux 实机运行验证（需在对应平台执行 `chmod +x` → 正常汉化 → `--rollback` 还原）；Release 发布后的下载验证。
>
> 已在本轮核实并移除：① `check.yml` 在本 PR 上的运行结果（success，run 43155412515）；② 对真实 GitHub Desktop 3.6.x 资源目录的失效项复核结果（step 9/10 均通过，失效项为 0）；③ 「第二个 issue 编号」已确认为 **#36**（见下）。

## 关联

- 目标分支：`cngege/GitHubDesktop2Chinese` 的 `main`（`710d02a`）；head 为 `1012905/GitHubDesktop2Chinese` 的 `main`（现 `b1a0921`）。
- 关联 #49（3.6.10 汉化后无法使用）—— 已在本 PR 一并修复，可随本 PR 关闭。
- 关联 #36（适配问题 / 询问是否有 macOS 版汉化）—— 本 PR 交付 macOS x64 / arm64 产物与 macOS 构建流程，该问题已获解决，可随本 PR 关闭。
- 相关历史：#48（macOS/Linux 跨平台适配，已合入 upstream）。
