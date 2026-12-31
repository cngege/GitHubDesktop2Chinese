# GitHubDesktop2Chinese

自动替换 GitHub Desktop 中文本为目标语言（中文）的程序，对频繁更新的版本兼容性较高，维护成本很低。

![Build](https://img.shields.io/github/actions/workflow/status/cngege/GitHubDesktop2Chinese/build.yml?label=build)
![映射检查](https://img.shields.io/github/actions/workflow/status/cngege/GitHubDesktop2Chinese/check.yml?label=映射检查)
![GitHub Release](https://img.shields.io/github/v/release/cngege/GitHubDesktop2Chinese)
![C++ / JSON](https://img.shields.io/badge/Cpp-json-blue?logo=cplusplus)
![GitHub License](https://img.shields.io/github/license/cngege/GitHubDesktop2Chinese)

## 目录

- [这是什么](#这是什么)
- [怎么使用它](#怎么使用它)
  - [命令行参数](#命令行参数)
  - [管理员权限（Windows 自动提权）](#管理员权限windows-自动提权)
  - [macOS 使用说明](#macos-使用说明)
  - [Linux 使用说明](#linux-使用说明)
  - [使用环境变量开启 GitHub Desktop 预览版选项](#使用环境变量开启-github-desktop-预览版选项)
- [其他](#其他)
  - [文件被其他程序占用导致的写入失败](#文件被其他程序占用导致的写入失败)
  - [程序窗口一闪而过](#程序窗口一闪而过)
- [我怎么帮助完成汉化或者后续更新时如何补充汉化](#我怎么帮助完成汉化或者后续更新时如何补充汉化)
  - [映射文件：localization.json](#映射文件localizationjson)
  - [minifier 敏感条目维护说明](#minifier-敏感条目维护说明)
- [怎么编译源代码](#怎么编译源代码)
- [项目目录结构](#项目目录结构)
- [维护者文档](#维护者文档)
- [第三方库](#第三方库)
- [已完成的功能](#已完成的功能)
- [星标(收藏)历史](#星标收藏历史)
- [感谢大家的群策群力](#感谢大家的群策群力)

## 这是什么

> 这是一个自动替换 GithubDesktop 中文本为目标语言文本的程序，
> 优点是对 GithubDesktop 频繁更新的版本变化兼容性比较高。
> 即便只有那么一两条失去了翻译，也只需要手动再修改添加一下即可，
> 项目维护成本很低

![展示图](https://github.com/lkyero/GitHubDesktop_zh/assets/28597788/3023d028-8f63-4919-8900-ab3e953a1f76)

## 怎么使用它

[GOTO BiliBili Video](https://www.bilibili.com/video/BV17HpSeHEaC/)

> 第一种方法: 下载或自行构建 GitHubDesktop2Chinese.exe 双击运行, 自动联网获取最新 localization.json 完成汉化  
> 第二种方法: 下载或自行构建 GitHubDesktop2Chinese.exe 和 localization.json 放在同一个文件夹。加载器会优先读取程序所在目录中的映射文件，即使从其他工作目录启动也能生效；也可用 `-j` 指定映射文件路径。
> macOS / Linux 用户下载对应架构的二进制，先 `chmod +x` 再运行（见下方平台说明）  
> GitHubDesktop 每次版本更新都需要运行一次此程序才能完成汉化

### 命令行参数

| 参数 | 说明 |
| --- | --- |
| `-g, --githubdesktoppath <目录>` | 指定 GitHub Desktop 的资源目录（`resources/app`，需含 `index.html`） |
| `-j, --json <文件>` | 指定 `localization.json` 路径；该文件不存在时，仅在其父目录存在且可写的情况下创建模板，并按实际结果提示 |
| `-r, --onlyfromremote` | 只从远程仓库读取 `localization.json` |
| `--rollback` | 用 `.bak` 备份还原汉化前的文件；还原失败会以非零退出码结束，脚本调用方请按退出码判断 |
| `--nopause` | 结束前不再暂停等待（适合脚本 / CI）。反过来，**没加该参数也不代表一定会等**：stdin 被重定向但仍有控制台时会改读 `CONIN$` 继续等待；完全没有控制台（纯管道 / CI）时按设计不暂停 |
| `--insecure-tls` | **已废弃**（保留仅为兼容旧脚本）：HTTPS 证书校验现已默认关闭，该参数不再产生任何效果 |

> **HTTPS 证书校验已默认关闭**，所有请求（含自更新下载）都不再验证服务器证书。
> 好处：企业中间人代理 / 自签证书环境下无需额外参数即可使用。
> 代价：链路上的中间人可以替换传输内容。自更新下载的文件仍会做 SHA-256 摘要校验，可挡住损坏或截断的文件，
> 但挡不住在传输链路上被同步替换的二进制与摘要。

### 管理员权限（Windows 自动提权）

<details>
<summary>点击展开提权机制说明</summary>

> Windows 下程序会**自动申请管理员权限**：当 GitHub Desktop 的资源目录不可写时，
> 程序会弹出 UAC 确认框，并以管理员身份重新启动自身继续完成汉化。

- **触发条件**：定位到要写入的资源目录后，程序会实际创建并删除一个临时文件来探测该目录是否可写；
  目录可写时不打扰用户，不可写时才申请提权。
- **判定范围仅限目录可写性**：上面的探测**只看目录能不能写**，不代表目标文件当前没被占用。目录可写但
  `main.js` / `renderer.js` 正被其它程序打开时，替换仍会以错误码 5 / 32 失败，此时**以管理员身份运行也无法绕过**
  （文件共享模式与权限无关，见[文件被其他程序占用导致的写入失败](#文件被其他程序占用导致的写入失败)）。
- **不会重复弹窗**：已经以管理员身份运行时不再申请；提权后的子进程也不会再次申请（避免无限重启）。
- **只有一个窗口**：提权后的进程会接管原进程的控制台窗口，输出仍显示在原来的黑窗口里，不会多弹一个；
  「关闭窗口二次确认」也只注册一次（此前父、子进程各注册一次，点 X 会弹两个确认框）。
- **提权结束会交代结果**：子进程退出后，父进程会打印它的退出码并暂停，失败原因不会跟着窗口一起消失。
- **状态会传递**：提权后的进程是新进程，父进程内存里的交互结果（开发者选项的选择、"是否自动更新"的选择）
  会一并传过去，不会让你重新选一遍。
- **提权失败**：用户取消 UAC 时程序会给出提示并以当前权限继续，此时汉化可能失败。
- **macOS / Linux**：没有 UAC 等价物（`sudo` 需要交互输入密码），程序无法自动提权；
  资源目录不可写时会提示改用 `sudo` 运行。

</details>

### macOS 使用说明

> macOS 版与 Windows 版功能一致（自动发现 GitHub Desktop、汉化、备份、回滚、开发者选项、失效检测、自动更新）。

- **下载**：从 [Releases](https://github.com/cngege/GitHubDesktop2Chinese/releases) 下载对应架构的二进制：
  - `GitHubDesktop2Chinese_macos_arm64` —— Apple Silicon（M1/M2/M3…）
  - `GitHubDesktop2Chinese_macos_x64` —— Intel 芯片
- **运行**：打开“终端”，进入文件所在目录后执行：
  ```bash
  chmod +x GitHubDesktop2Chinese_macos_arm64
  ./GitHubDesktop2Chinese_macos_arm64
  ```
- **自动发现**：程序会自动扫描 `/Applications` 与 `~/Applications` 下的 `GitHub Desktop.app`，读取其版本号并定位 `Contents/Resources/app/` 下的 `main.js`/`renderer.js`；若未找到，会提示手动输入目录（与 Windows 的 `-g` 参数行为一致）。
- **首次运行被拦截？** 若 macOS 提示“无法验证开发者”，前往 `系统设置 → 隐私与安全性` 点击“仍要打开”；或临时执行 `xattr -d com.apple.quarantine <文件>`。
- **移除汉化**：执行 `./GitHubDesktop2Chinese_macos_arm64 --rollback` 即可从备份还原汉化前的文件。
- **代理**：自动读取 `HTTPS_PROXY`/`https_proxy` 环境变量与系统代理（解析 `scutil --proxy`）。

### Linux 使用说明

> **重要前提**：GitHub Desktop **没有官方 Linux 版本**。Linux 上使用的是社区分支 [shiftkey/desktop](https://github.com/shiftkey/desktop)（提供 deb/rpm/AppImage/Flatpak/AUR 安装包）。本程序支持该分支汉化。

- **下载**：从 [Releases](https://github.com/cngege/GitHubDesktop2Chinese/releases) 下载 `GitHubDesktop2Chinese_linux_x64`。
- **运行**：打开终端，进入文件所在目录后执行：
  ```bash
  chmod +x GitHubDesktop2Chinese_linux_x64
  ./GitHubDesktop2Chinese_linux_x64
  ```
- **自动发现**：程序会按优先级扫描以下安装根下的 `resources/app`（含 `index.html` 即视为有效）：
  - `/usr/lib/github-desktop`（deb/rpm 安装）、`/usr/lib64/github-desktop`、`/usr/local/lib/github-desktop`、`/usr/share/github-desktop`、`/opt/github-desktop`
  - Flatpak 安装目录：`/var/lib/flatpak/app/io.github.shiftey.Desktop/current/active/files/github-desktop`（系统级）与 `~/.local/share/flatpak/app/io.github.shiftey.Desktop/current/active/files/github-desktop`（用户级）
  - 用户级安装 `~/.local/share/github-desktop`
- **AppImage/Flatpak 用户注意**：AppImage 是单文件（运行时才挂载出资源目录），无法静态扫描；部分 Flatpak 布局也无法命中。此时请用 `-g` 手动指定资源目录：
  ```bash
  # AppImage 示例：先挂载找到 resources/app 路径，再执行
  ./GitHubDesktop2Chinese_linux_x64 -g /usr/lib/github-desktop/resources/app
  ```
- **进入开发者选项**：Linux 上无法检测 Shift 按键（无可靠的无窗口修饰键 API），请用命令行入口：
  ```bash
  ./GitHubDesktop2Chinese_linux_x64 dev -d
  ```
- **移除汉化**：执行 `./GitHubDesktop2Chinese_linux_x64 --rollback` 从备份还原。
- **代理**：自动读取 `HTTPS_PROXY`/`https_proxy` 环境变量与 GNOME 系统代理（解析 `gsettings`）。

### 使用环境变量开启 GitHub Desktop 预览版选项

> 内部脚本预览版判断机制  
```javascript
	const nn = !1;
	function rn() {
		return !nn && "1" === process.env.GITHUB_DESKTOP_PREVIEW_FEATURES
	}
	// rn() 返回true时，开启预览版机制
```

 - **设置环境变量开启预览版选项**  

```cmd
 > set GITHUB_DESKTOP_PREVIEW_FEATURES=1
 > "GitHub Desktop.lnk"
```
 - **加载器不再提供「按提示自动开启预览版功能」**：旧映射文件里的 `select` 规则会改写
   `GITHUB_DESKTOP_PREVIEW_FEATURES` 并强制置真，GitHub Desktop 3.6.10 起会暴露未完成的
   `open-in-copilot-app` 等菜单项，renderer 在 `fatal-error.ts` 遇到未知菜单 id 直接崩溃。
   loader 现无条件跳过这类规则（与 `enable` 值、映射文件版本、资源文件是否匹配关键字都无关），
   因此手动把 `enable` 改回 `true` 或使用很老的本地 `localization.json` 也不会写入；
   `--rollback` 还原后重新汉化同样不会重新注入。
 - 上面的**环境变量方式属于用户主动设置，loader 无法干预**；在 3.6.10 上同样可能触发
   上述崩溃，不建议开启。

## 其他

> 如果报错提示找不到openssl 的dll文件，请更新到[最新版](https://github.com/cngege/GitHubDesktop2Chinese/releases)  
> 如果你有任何建议可以提issues.

> [!tip]
> 如果打开 GitHubDesktop2Chinese.exe 时程序不运行或一闪而过， 或发现缺失 `MSVCP140_ATOMIC_WAIT.dll`，可以尝试下载微软运行库 [Microsoft Visual C++ Redistributable 14.42.34433.0](https://learn.microsoft.com/zh-cn/cpp/windows/latest-supported-vc-redist?view=msvc-170)。  
> 找到 `最新的 Microsoft Visual C++ 可再发行程序包版本`，选择与你相应的操作系统的版本进行下载（比如64位的电脑选择 `vc_redist.x64.exe`，32位的电脑选择 `vc_redist.x86.exe`），安装即可。  
> 如果安装了最新 VC++ 运行库依旧无法运行，请检查程序所在目录下是否残留 MSVCP140.dll、VCRUNTIME140.dll 等文件，如有请删除。  
> 其它闪退原因见[程序窗口一闪而过](#程序窗口一闪而过)。

> macOS 首次运行被拦截见[macOS 使用说明](#macos-使用说明)；预览版选项导致的崩溃见[预览版选项](#使用环境变量开启-github-desktop-预览版选项)。

### 文件被其他程序占用导致的写入失败

> 汉化写回是「先写目标同目录的临时文件，再原子替换 `main.js` / `renderer.js`」。
> 如果目标文件正被别的程序以**不含 `FILE_SHARE_DELETE`** 的句柄打开，替换这一步会失败，
> Windows 给出的是**错误码 5（拒绝访问）**，也可能是 32 / 33（文件被占用）——**这不是权限不足**。

- **已确认案例**：用 **notepad--** 打开着 `renderer.js` 没关闭就运行加载器。同理，VS Code / Notepad++ 等编辑器、
  预览窗格、索引或同步工具打开这两个文件都会触发。
- **怎么确认是谁占着**：`resmon`（资源监视器）→ CPU → 「关联的句柄」里搜 `renderer.js`，或在任务管理器里结束可疑进程；
  最省事的办法是先关掉所有打开过 `main.js` / `renderer.js` 的程序再重试。
- **程序怎么提示**：写入 / 替换失败时不再只看错误码下结论（Windows 下占用、只读、权限三类都会报 5），
  而是实际探测后区分**目标只读属性、目标被其它程序占用、目标文件本身无写权限(ACL)、目录不可写**四种成因，
  都排除时才提示「疑似安全软件拦截」；每条提示都带上原始错误码便于回报。
  只有疑似占用才会重试（最多 3 次、总耗时约 600ms），只读 / ACL / 目录不可写这类确定性失败立即返回。
  若临时文件也清不掉，会告警并给出残留文件的绝对路径，按该路径手动删除即可。
- **正确处置**：关闭占用程序后重新运行加载器；原文件在失败时保持完整，不需要手工修复。
- **以管理员身份运行不能绕过文件占用**：能否替换文件取决于对方句柄的共享模式，与是否管理员无关，
  管理员 / SYSTEM 同样动不了被独占句柄占着的文件。「以管理员身份运行」与杀软白名单只对
  **目标文件或目录 ACL 不可写**（见[自动提权](#管理员权限windows-自动提权)）和**安全软件拦截**这两类情况有效。

### 程序窗口一闪而过

> 双击运行后窗口瞬间关闭、看不到任何输出时：

- 程序遇到未捕获的异常时会**先打印异常码与含义再暂停**（`0xC0000005` 访问违例、`0xC0000409` 栈溢出或安全检查失败、
  `0xE06D7363` 未处理的 C++ 异常）；自更新成功、提权子进程返回、映射文件版本过低且未强制继续、
  命令行参数解析错误 / `--help` 等出口同样会暂停，不再静默关窗。
- 仍然闪退的话，多半是启动阶段就崩了：按本节开头的 VC++ 运行库提示，检查 exe 同目录是否残留
  `MSVCP140.dll`、`VCRUNTIME140.dll` 等旧版运行库 DLL 并删除。
- 也可以打开事件查看器（`eventvwr`）→ Windows 日志 → 应用程序，找 `Application Error` / WER 记录，
  看「异常代码」一栏，提 issue 时附上这个码。
- 用管道 / 脚本调用时（stdin 不是控制台）按设计**不会等待按键**，需要自己保留输出：
  `GitHubDesktop2Chinese.exe > log.txt 2>&1`。

## 我怎么帮助完成汉化或者后续更新时如何补充汉化

> 只需要克隆仓库，阅读 `json/localization_notes.md`，注意一些编写时的事项, 然后在 `json/localization.json` 文件中参照已经写过的格式补充要汉化的条目即可。  
> 将此文件放在程序目录下,确保程序可以读取运行 然后提交PR  
> 如果你写了部分翻译条目，可以先将其放在 `main_dev` 或者 `renderer_dev` 条目中, 然后按下 `shift` 运行软件, 开启 `仅替换指定映射项，以优化汉化作者替换时间` 进行汉化测试  
  完成之后, 将对应条目移动到 `main` 或 `renderer` 数组最后, 提交PR

### 映射文件：localization.json

> 此文件存储所有 GitHubDesktop 中英文文本到本地化(中文)文本之间的映射，  
> 使用正则匹配的方式 将包含英文字符串的文本替换为包含中文字符串的文本。  
> 项目更新主要更新此文件。

- 路径: [项目目录]/json/localization.json
- 主节点 - version(int): 此json文件的版本,此值仅会因未来格式更新而更新
- 主节点 - minversion(string): 需要最低的加载器版本
- 主节点 - tip(array[string]): 用于在加载器中显示的通知信息
- 主节点 - select(JSON): 本地化时提示进行选择性修改
  - array[]
    - replaceFile(string): 进行替换的文件
    - tooltip(string): 提示信息
    - enable(bool)：此条是否启用
    - replace(array[]): 二维数组, 用户启用时的替换项
- 主节点 - main(array): 存储用于替换 GitHubDesktop 的 main.js 的映射
- 主节点 - main_dev(array): 存储用于替换 GitHubDesktop 的 main.js 的映射,区别于开发时快速替换
- 主节点 - renderer(array): 存储用于替换 GitHubDesktop 的 renderer.js 的映射
- 主节点 - renderer_dev(array): 存储用于替换 GitHubDesktop 的 renderer.js 的映射,区别于开发时快速替换

> 每条规则形如 `[匹配正则, 替换文本]`，还可以带两个可选项：
> 第 3 项是「关键字定位串」（用它捕获的内容填充替换串里的 `#{n}` 占位符），
> 第 4 项是「平台限定」（`"windows"` / `"macos"` / `"linux"`，可用逗号分隔多个）。
> 同一段文案在 Windows 与 macOS 上措辞不同（如 `File > Options.` 与 `GitHub Desktop > Settings.`），
> 用平台限定写两条即可；非当前平台的规则不会被替换，也不会被算成失效项。
> 详见 [json/localization_notes.md](json/localization_notes.md)。

### minifier 敏感条目维护说明

> GitHub Desktop 的 `main.js`/`renderer.js` 是**压缩后**的产物，变量名由压缩器分配（如 `Ae`、`xe`、`EH`、`ZB`），
> 且不同版本/不同打包轮次可能采用**不同的压缩形态**。这是大部分"失效项"的根源，编写正则时务必注意。

#### 两种 createElement 形态

同一份 `renderer.js` 里常常同时存在两种写法：
- `Ae.createElement(...)` —— 无调用括号的别名（多数）
- `xe().createElement(...)` —— 带调用括号（少数）

**不要**写死成 `(.)\(\)\.createElement`（只能匹配带括号形态），也**不要**写死成 `Ae\.createElement`（升级后别名一变就失效）。  
应使用同时兼容两者的写法：

```
([A-Za-z$_][\w$]*(?:\(\))?)?\.createElement
```

#### 捕获组与替换串回填必须配套

- 正则里的占位符请使用**捕获组** `(...)` 而非非捕获组 `(?:...)`，否则其后的 `$N` 编号会错位，回填出类似 `strong().createElement(...)` 的**非法代码**（程序运行时报错）。
- 替换串中若引用别名，写 `$1.createElement` 即可（捕获组已含可选括号）；匹配到 `Ae` 回填 `Ae.createElement`，匹配到 `xe()` 回填 `xe().createElement`，两种都合法。
- 优先用**固定文案做锚点**（如 `createElement("strong"`、`"Pull requests targeting "`），少用 `(.)/(..)` 这类单字符占位符，可显著降低升级失效概率。

#### 改完如何自查（不用等 CI）

CI（`check.yml`）会用 `--invalidcheck` 对 `json/localization.json` 全量校验，有任何失效项即挂；  
此外 CI 还会跑 `tests/check_localization.js` 做同语义复核，在日志里直接列出每一条失效项。

本地自查方式：下载对应版本的 `-x64-full.nupkg`，解压取 `lib/net45/resources/app/` 下的 `main.js`/`renderer.js`，然后运行：

```bash
node tests/check_localization.js json/localization.json <解压出的 app 目录>
```

输出 `失效项总数: 0` 即通过；否则会逐条列出失效正则，按上面的规则修正即可。
需要同时校验开发映射（`main_dev` / `renderer_dev`）时在命令末尾加 `--dev`；CI 默认只校验正式映射。

## 怎么编译源代码

> 下载克隆项目 本地使用VS2022 使用CMAKE打开（直接用vs2022打开项目文件夹），即可构建

<details>
<summary>点击展开 Windows 构建踩坑：STL1001（编译器与头文件来自不同版本）</summary>

本机装了多个 MSVC 工具集时，CMake 缓存里的编译器路径可能与 `INCLUDE` 里的头文件来自不同版本，
编译会报 `error C2338: static_assert failed: 'error STL1001: Unexpected compiler version ...'`：

```text
C:\...\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x64\cl.exe   <- 编译器（旧）
C:\...\VC\Tools\MSVC\14.51.36231\include\yvals_core.h      <- 头文件（新）
```

原因：`vcvars64.bat` 默认启用最新工具集，而旧的构建目录里 `build.ninja` 仍指向旧的 `cl.exe`。
解决办法（二选一）：

- **重新探测编译器**（推荐，自动对齐当前工具集）：

  ```bat
  del "%BUILD%\CMakeFiles\*\CMakeCXXCompiler.cmake"
  del "%BUILD%\CMakeFiles\*\CMakeCCompiler.cmake"
  cmake -S . -B %BUILD%   :: 重新 configure
  cmake --build %BUILD%
  ```

- **退到稳定版工具集**（让编译器与头文件都来自同一版本）：

  ```bat
  call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" -vcvars_ver=14.44
  cmake --build %BUILD%
  ```

> 根本原因是 CMake 把 `cl.exe` 的绝对路径写进了缓存；VS 升级后工具集目录变了，缓存不会自动跟着变。

</details>

### macOS 构建说明

> 需要通过 [Homebrew](https://brew.sh/) 安装 `openssl@3`：`brew install openssl@3`

```bash
# 使用预设（推荐）
cmake --preset macos-release       # 生成于 out/build/macos-release
cmake --build out/build/macos-release

# 或手动指定（Apple Silicon 示例）
cmake -B build -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_SYSTEM_PROCESSOR=arm64 \
      -DOPENSSL_ROOT_DIR=$(brew --prefix openssl@3)
cmake --build build
```

- macOS 上不使用 `openssl-proj/` 的 Windows 预编译库，改用 Homebrew 的 `openssl@3`。
- 若同时安装了多个 OpenSSL，请用 `-DOPENSSL_ROOT_DIR` 显式指向 Homebrew 的安装目录。
- 构建产物为无后缀的可执行文件 `GitHubDesktop2Chinese`，可自行重命名（如加 `_macos_arm64` 后缀）。

### Linux 构建说明

> 需要通过系统包管理器安装 OpenSSL 开发库（提供 `find_package(OpenSSL)` 所需的头文件与库）：
> - Debian/Ubuntu：`sudo apt-get install libssl-dev`
> - Fedora/RHEL：`sudo dnf install openssl-devel`
> - Arch：`sudo pacman -S openssl`（通常已预装）

```bash
# 使用预设（推荐）
cmake --preset linux-release         # 生成于 out/build/linux-release
cmake --build out/build/linux-release

# 或手动指定
cmake -B build -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_SYSTEM_PROCESSOR=x86_64
cmake --build build
```

- Linux 上直接使用系统 OpenSSL（不使用 `openssl-proj/` 的 Windows 预编译库，也无需 Homebrew）。
- termios/signal/popen 等能力由 libc 提供，无额外框架依赖。
- 构建产物为无后缀的可执行文件 `GitHubDesktop2Chinese`，可自行重命名（如加 `_linux_x64` 后缀）。
- 架构由 `CMAKE_SYSTEM_PROCESSOR` 自动识别（x86_64 / aarch64）。

## 项目目录结构

> 目录按「入口 / 平台抽象 / 第三方头文件 / 映射数据 / 测试 / 发布产物 / CI」分层。
> 所有路径都被 CMake、CI 工作流或本文档引用，移动/重命名时须同步更新这些引用。

| 路径 | 用途 |
| --- | --- |
| `GitHubDesktop2Chinese.cpp` / `GitHubDesktop2Chinese.h` | 程序入口：命令行、替换流程、自更新 |
| `Utils/` | 跨平台抽象（`platform.hpp` + `platform_win/mac/linux.hpp`）、通用工具（`utils.hpp`）、可单测纯逻辑（`net_parse.hpp`、`localization_text.hpp`、`sha256.hpp`） |
| `include/` | 随仓库分发的第三方头文件：spdlog / nlohmann-json / cpp-httplib / WinReg / VersionParse |
| `openssl-proj/include/`、`openssl-proj/lib/` | Windows 预编译 OpenSSL 头文件与静态库；`lib/` 由 CMake 按需下载（下载后校验 SHA256），已被 `.gitignore` 忽略 |
| `json/` | 翻译映射 `localization.json` 与编写注意事项 `localization_notes.md` |
| `tests/` | 平台无关回归测试（C++ / CTest）与映射失效项复核脚本（Node.js） |
| `dist/` | 随仓库发布的 6 个平台二进制：Windows x64 / x86、Linux x64 / arm64、macOS x64 / arm64 |
| `.github/workflows/` | `build.yml`（打 tag 构建全平台并发布）、`check.yml`（PR 与映射变更校验）、`build-unix.yml`（手动触发，交叉验证 Linux/macOS 构建） |
| `CMakeLists.txt`、`CMakePresets.json` | 构建定义与 Windows/macOS/Linux 预设 |
| `README.md`、`docs/RELEASING.md`、`ReleaseBody.md`、`LICENSE.txt` | 使用文档、发布流程、Release 说明、许可证 |

> **CI 工作流里的第三方 action 已固定到完整 commit SHA**（形如 `owner/repo@<40 位 SHA>  # v1.2.3`），
> 避免可变 tag 被篡改后自动执行恶意代码。升级某个 action 时需同时更新 SHA 与后面的版本注释：
> 用 `git ls-remote https://github.com/<owner>/<repo>.git refs/tags/<tag>` 取该 tag 指向的 commit，
> 再用 GitHub API `/repos/<owner>/<repo>/commits/<sha>` 确认其 `object.type` 为 `commit`。

## 维护者文档

- [发布流程（Release）](docs/RELEASING.md)：打 tag 触发 CI、产物清单、本机构建、版本号约定与发布后校验。

## 第三方库  
感谢以下诸位提供的优质的开源项目  

- CLI: https://github.com/CLIUtils/CLI11  
- HttpLib: https://github.com/yhirose/cpp-httplib  
- nlohmann/json: https://github.com/nlohmann/json  
- spdlog: https://github.com/gabime/spdlog  
- WinReg: https://github.com/GiovanniDicanio/WinReg  

## 已完成的功能

<details>
<summary>点击展开历史记录</summary>

- [x] json文件格式修改,用于标识文件版本、最低支持加载器（GitHubDesktop2Chinese.exe）的版本
- [x] 加载器加入程序版本宏定义
- [x] 加载器支持替换映射的第三个参数,即查找参数,将第三个参数（如果有）进行全局正则查找,
      将匹配到的结果在第二个参数中进行特殊字符的替换，替换标记为 `#{number}`
- [x] 加载器检查json文件所需最低版本是否满足需求,如果不满足且定义了 `--nopause` 则提示后退出,
      否则提示后询问是否强制替换
- [x] 加载器在没有定义 `--nopause` 的情况下,在替换之前进行一次暂停,以便用户自行确认信息后是否往下执行
- [x] 加载器自动检测更新，用户可以选择一键自动更新
- [x] 提示确认后自动更新
- [x] JSON文件附加描述文本，在加载器中显示
- [x] 加载器显示所有项目参与者并在汉化后显示
- [x] 汉化异常后恢复汉化前文件
- [x] 改动json格式允许进行提示后选择性汉化
- [x] 在映射文件中添加转为预览版
- [x] 支持使用系统http代理,包括环境变量和读系统代理注册表
- [x] 下载更新的断点续传功能
- [x] 读取GitHub Desktop的最新版和本地版本比较，如果有新版，则用其他颜色给出提示

</details>

## 星标(收藏)历史

![Star History Chart](https://star-history.dera.page/svg?repos=cngege/GitHubDesktop2Chinese&type=Date)

## 感谢大家的群策群力

![Contributors](https://contrib.rocks/image?repo=cngege/GitHubDesktop2Chinese)
