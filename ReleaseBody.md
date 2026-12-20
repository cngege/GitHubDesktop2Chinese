
### 1.3.1 更新内容

#### 修复与加固
- 写入 / 替换失败不再一律提示「权限不足或被杀软拦截」：Windows 下占用、只读、权限三类失败共用错误码 5，光看码区分不了，现改为对目标实际探测后区分**目标只读属性 / 目标被其它程序占用 / 目标文件本身无写权限(ACL) / 目录不可写**四类，都排除时才提示疑似安全软件拦截；提示中保留原始错误码，并写明「以管理员身份运行无法绕过文件占用」
- 仅在疑似占用类错误码（5 / 32 / 33）且探测不属确定性成因时才对原子替换做重试（最多 3 次、总耗时约 600ms）；只读、ACL 类确定性失败不再无谓重试
- 临时文件清理失败时告警并给出残留文件的绝对路径，不再静默留下临时文件
- 修复"写进去但没落盘也算成功"：POSIX 下 `ofstream::close()` 的失败（磁盘满 / 配额耗尽往往在刷盘时才暴露）原先没有检查，会把内容不完整的临时文件替换到 `main.js` / `renderer.js`；Windows 侧同一路径补上刷盘校验。现在刷盘/关闭失败会判定为写入失败、清理临时文件并跳过替换
- 新增致命异常保护：未捕获的 SEH 异常与 `terminate` 会先打印异常码与含义（`0xC0000005` 访问违例、`0xC0000409` 栈溢出或安全检查失败、`0xE06D7363` 未处理的 C++ 异常）再暂停，不再静默关窗
- `PAUSE` 加固：读键前丢弃积压的控制台输入（此前残留按键会让「按任意键继续」瞬间返回）；stdin 被重定向但仍有控制台时改为直接读 `CONIN$`
- 补齐原先没有暂停就退出的出口：自更新成功、提权子进程返回（父进程打印子进程退出码）、映射文件版本过低且用户未强制继续、命令行参数解析错误 / `--help`
- 提权子进程不再重复注册「关闭窗口二次确认」：此前父、子进程各注册一次，点 X 会弹两个确认框
- `-j` 指定的映射文件不存在时，只有在父目录存在且可写的情况下才创建模板，并按实际结果措辞（此前目录不可写时会静默失败却报告「已创建」）
- `--rollback` 还原失败改为返回非零退出码（此前只打 error，退出码恒为 0）
- 文档：README 新增「文件被其他程序占用导致的写入失败」「程序窗口一闪而过」两节排查说明，并明确自动提权的判定边界

#### ⚠️ 升级前必读（行为变更）
- **失败提示语义变化**：同一类失败在旧版可能被写成「权限不足」，现按只读 / 占用 / 目标文件 ACL / 目录不可写分类（都排除才提示疑似安全软件拦截）并带上原始错误码。按提示文字做关键字匹配的脚本请改按退出码判断结果。
- **文件占用无法靠提权绕过**：目标文件被其它程序（已确认案例：notepad-- 打开着 `renderer.js`）以不含 `FILE_SHARE_DELETE` 的句柄打开时，替换会返回错误码 5，管理员 / SYSTEM 同样失败，需先关闭占用程序。管理员权限与杀软白名单只对「目标文件 / 目录 ACL 不可写」「安全软件拦截」这两类情况有效。
- **占用类错误码会短暂重试**：仅 5 / 32 / 33 且探测不属确定性成因时触发，最多 3 次、总耗时约 600ms；失败后目标文件依旧保持原样。
- **`--rollback` 退出码变化**：还原失败由恒 0 改为非零。批量回滚的脚本调用方需按退出码判断是否成功。
- **暂停行为变化**：stdin 不是控制台（管道 / 重定向 / CI）且完全没有控制台时按设计不等待按键；有控制台时会改读 `CONIN$` 并丢弃积压按键后再等待。无人值守运行请显式加 `--nopause`。
- **`-j` 不再谎报「已创建」**：父目录不存在或不可写时会明确提示创建失败，不会先写文件再报错。
- 原有命令行参数全部保留，本次未移除任何参数。

### 1.3.0 更新内容

#### 新增功能
- 新增 macOS（Apple Silicon arm64 / Intel x64）与 Linux x86_64 / arm64 支持，Release 产物由 2 个 Windows 二进制扩展为 6 个平台二进制
- 新增跨平台安装发现（macOS `/Applications`、Linux deb/rpm 等）与系统代理读取（`scutil --proxy` / `gsettings`）
- 新增 Windows UAC 自动提权：资源目录不可写时自动弹 UAC 并以管理员身份重启自身继续汉化，提权后的进程接管原控制台窗口（不额外弹黑窗口），已提权或目录可写时不打扰用户；父进程的开发者选项与"是否自动更新"的选择会一并传给提权后的进程，不会重复询问
- 新增平台无关逻辑回归测试（`platform_logic_tests`）与映射文件失效项独立复核（`tests/check_localization.js`）
- 更新映射文件，适配 GitHub Desktop 3.5.11～3.6.10，并统一 minifier 别名写法

#### 修复与加固
- 修复 Windows 安装发现（改为只读注册表 + 本地 app 目录回退）、非 ASCII 安装路径写入失败
- 修复读取失败时把空串写回 `main.js`/`renderer.js`、替换串中 `$` 未转义导致内容被吞
- 修复写入失败仍返回 0、异常未统一捕获导致终止、网络请求无超时、交互输入无 EOF 保护
- 修复自更新命令路径未加引号（路径含空格/中文/`&` 时失败）、下载大小未校验、服务器忽略 Range 时临时文件残留
- 远程读取与自更新不再校验 HTTPS 服务器证书（按需求默认关闭，见「升级前必读」）
- 修复预览版特性残留（#48/#49）：loader 无条件跳过改写 `GITHUB_DESKTOP_PREVIEW_FEATURES` 或注入未完成菜单项的规则，手动 `enable:true`、很老的本地 json、`--rollback` 后重汉化均不再触发 3.6.10 未知菜单 id 崩溃
- 修复自更新固定取 `assets[0]`：改为按平台/架构产物名精确匹配，找不到当前平台产物时跳过更新并告警，不再下载、执行其它平台的二进制
- 修复映射文件中单条非法正则导致整轮替换中断并写回「只翻译一半」的 `main.js`/`renderer.js`；处理异常时保持原文件不变并返回非零退出码，`--invalidcheck` 不再漏检其后条目
- 修正 macOS / Linux arm64 构建被标记为 x64 的问题：新增 `CURRENT_PLATFORM_ISARM64`，运行时正确显示 arm64
- 构建期下载 Windows OpenSSL 预编译库启用 TLS 证书校验，并在下载后校验固定 SHA256（期望值已写死在 `CMakeLists.txt`，不符即中止配置）；补齐标准库头文件依赖，消除成员初始化顺序、`wstring`/`isdigit` 与弃用告警
- 汉化结果改为「写临时文件 + 原子替换」：写入过程中目标文件始终保持完整内容，进程中断或写入失败不再留下半个文件（此前 `CREATE_ALWAYS` 直接截断目标）
- 自更新下载完成后校验 SHA-256：发布端在 Release 中提供与产物同名的 `<产物名>.sha256` 附属文件时自动比对，不符即删除临时文件且不执行；未提供时保持原有「仅大小校验」行为
- `std::Version` 迁出 `namespace std`（向标准命名空间注入自定义类型属未定义行为），改为 `version_parse::Version`；命令行与外部行为不变
- 映射文件清理 6 条永不生效的重复条目（同模式重复，排在前面的一条已全局替换，后面那条永远匹配不到），汉化输出逐字节不变
- 新增 Linux arm64（aarch64）CI 产物，`dist/` 现有 6 个平台二进制；`build-unix.yml` 常驻 main，可手动触发交叉验证 Linux/macOS 构建
- CI 工作流将第三方 action 固定到完整 commit SHA；`.gitattributes` 精简并显式声明二进制产物，`.gitignore` 补齐 CI 构建目录与自更新临时文件
- 文档与目录整理：`json/关于一些注意事项.txt` 转为 `json/localization_notes.md`，README 增加「项目目录结构」章节，校验脚本支持可选的 `--dev` 段检查
- `dist/` 中的 6 个平台二进制均已用本次源码重新编译（v1.3.0 Release）：Windows x64 / x86、Linux x64 / arm64、macOS x64 / arm64

#### ⚠️ 升级前必读（行为变更）
- **默认关闭 HTTPS 证书校验**：所有请求（含自更新下载）都不再验证服务器证书，企业代理 / 自签证书环境下无需任何额外参数。代价是链路上的中间人可以替换传输内容：自更新下载的文件仍会做 SHA-256 摘要校验，可挡住损坏或截断的文件，但挡不住在传输链路上被同步替换的二进制与摘要。`--insecure-tls` 参数保留仅为兼容旧脚本，已无实际作用。
- **Windows 自动申请管理员权限**：定位到资源目录后程序会探测其是否可写，不可写时弹 UAC 并以管理员身份重启自身继续汉化；用户取消 UAC 时程序会以当前权限继续（汉化可能失败）。macOS / Linux 无 UAC 等价物，仍需 `sudo` 运行。
- **写入失败改为非零退出码**：此前写入失败仍返回 0（失败不会被发现）。CI / 脚本调用方请按退出码判断结果。
- **自更新按平台产物名匹配**：Release 资产中若找不到当前平台/架构对应的产物，会打印告警并跳过自动更新（此前可能误下其它平台二进制）。
- **`--rollback` 不再依赖 `localization.json` 与更新检查**：可离线从 `.bak` 备份还原汉化前文件。
- **Linux 无法检测 Shift 按键**：进入开发者选项请用 `./GitHubDesktop2Chinese_linux_x64 dev -d`。
- **汉化结果改为原子替换**：写文件先落到同目录临时文件再原子替换目标。目标文件若被其它程序占用或设为只读，写入会失败并保留原文件不变（错误提示「该文件保持原样」），需关闭占用或去掉只读属性后重试。
- **自更新摘要校验**：v1.3.0 起每个 Release 产物均随附 `<产物名>.sha256`，自更新默认进行 SHA-256 校验；校验不通过将删除临时文件并终止更新。发布端未提供该文件时行为与旧版一致（仅校验文件大小）。
- 原有命令行参数全部保留，本次未移除任何参数。


<!--
#### 修复BUG:
- 

#### 更新内容:
- 

-->


### 程序说明  
1. 可以仅下载二进制程序,双击运行后自动汉化  
2. 如果运行提示出错,可重试或下载[此JSON文件](https://github.com/cngege/GitHubDesktop2Chinese/blob/master/json/localization.json)后放在同目录后运行二进制程序  
3. **若使用GitHub 仓库作为json文件源，请升级加载器到最新版本**
4. `GitHubDesktop2Chinese.exe` 为64位程序
5. `GitHubDesktop2Chinese_x86.exe` 为32位程序
6. 如果汉化后主程序无法打开，请更新加载器后执行参数 `GitHubDesktop2Chinese.exe dev --translationfrombak` 或执行 x86.exe程序
7. 资源目录不可写时程序会自动申请管理员权限（UAC），确认后以管理员身份继续汉化；不想授权可取消，程序会以当前权限继续并提示可能失败

### macOS 程序说明
1. `GitHubDesktop2Chinese_macos_arm64` 为 Apple Silicon（M1/M2/M3…）版本，`GitHubDesktop2Chinese_macos_x64` 为 Intel 芯片版本
2. 在“终端”中运行，首次需添加可执行权限：`chmod +x GitHubDesktop2Chinese_macos_*`
3. 若被 macOS 安全机制拦截（“无法验证开发者”），前往 `系统设置 → 隐私与安全性` 点击“仍要打开”，或执行 `xattr -d com.apple.quarantine <文件>`
4. 程序会自动发现 `/Applications` 与 `~/Applications` 下的 `GitHub Desktop.app`（读取其版本号并定位 `Contents/Resources/app/` 下的资源文件），无需手动指定目录
5. 移除汉化：执行 `./GitHubDesktop2Chinese_macos_* --rollback` 从备份还原
6. 代理：自动读取 `HTTPS_PROXY`/`https_proxy` 环境变量与系统代理（`scutil --proxy`）
7. macOS 无 UAC 等价物，程序无法自动提权：资源目录不可写时请用 `sudo` 运行

### Linux 程序说明
1. `GitHubDesktop2Chinese_linux_x64` 为 Linux x86_64 版本
2. **重要**：GitHub Desktop 没有官方 Linux 版本，Linux 上使用的是社区分支 [shiftkey/desktop](https://github.com/shiftkey/desktop)（deb/rpm/AppImage/Flatpak/AUR）
3. 在终端中运行，首次需添加可执行权限：`chmod +x GitHubDesktop2Chinese_linux_x64`
4. deb/rpm 安装可自动发现资源目录（`/usr/lib/github-desktop/resources/app` 等）；**AppImage/Flatpak 需用 `-g` 手动指定资源目录**（AppImage 为单文件无法静态扫描）
5. Linux 上无法检测 Shift 按键，进入开发者选项请用：`./GitHubDesktop2Chinese_linux_x64 dev -d`
6. 移除汉化：执行 `./GitHubDesktop2Chinese_linux_x64 --rollback` 从备份还原
7. 代理：自动读取 `HTTPS_PROXY`/`https_proxy` 环境变量与 GNOME 系统代理（`gsettings`）
8. Linux 无 UAC 等价物，程序无法自动提权：资源目录不可写时请用 `sudo` 运行
