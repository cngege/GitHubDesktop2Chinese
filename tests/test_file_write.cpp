// utils::WriteFile（同目录临时文件 + 原子替换）的回归测试 —— 对应 issue #55
// 覆盖：正常替换、目标不存在、目标只读/目录不可写、目标被其他程序的句柄占用
//       （issue #55 里 notepad-- 以不含 FILE_SHARE_DELETE 的共享模式打开 renderer.js，
//        MoveFileExW 返回 ERROR_ACCESS_DENIED 而非 ERROR_SHARING_VIOLATION）。
//
// 每条失败路径都断言三件事：
//   1) WriteFile 返回 false；
//   2) 目标文件逐字节保持原有内容（不会留下半个文件或残缺内容）；
//   3) 目录里不残留 "<目标>.tmp-<pid>-<seq>" 临时文件（按 ".tmp-" 前缀枚举，不看总数）。
//
// 与 test_platform_logic 保持同一约定：check/check_eq/check_eq_str 输出 "OK / FAIL"，
// 全部通过时最后打印 "ALL PASS"，退出码 0；有失败退出码 1。
// CTest 侧沿用 FAIL_REGULAR_EXPRESSION="FAIL" 与 PASS_REGULAR_EXPRESSION="ALL PASS"。
//
// 依赖：只用 std + Utils/utils.hpp（utils.hpp 会带进 httplib/spdlog，
// 头文件搜索路径与 OpenSSL 依赖见 CMakeLists.txt 测试段）。

#include <string>
#include <vector>
#include <cstdio>
#include <cstdint>
#include <chrono>
#include <fstream>
#include <iterator>
#include <filesystem>
#include <system_error>

#include "Utils/utils.hpp"    // 被测实现：utils::WriteFile / WriteFileRaw / ReplaceFileAtomic

// 注：fs 别名由 Utils/utils.hpp 提供（namespace fs = std::filesystem;）
#if !defined(_WIN32) && !defined(_WIN64)
    #include <unistd.h>       // ::geteuid（root 下权限位不生效，需要跳过用例）
#endif

//////////////////////////////////////////////////////////////////////////
// 测试框架（与 tests/test_platform_logic.cpp 保持一致）
//////////////////////////////////////////////////////////////////////////

static int g_failures = 0;

static void check(bool cond, const char* name, const char* detail = "") {
    if(cond) {
        std::printf("OK   %s\n", name);
    } else {
        std::printf("FAIL %s %s\n", name, detail);
        g_failures++;
    }
}

template <typename T>
static void check_eq(const T& actual, const T& expected, const char* name) {
    if(actual == expected) {
        std::printf("OK   %s\n", name);
    } else {
        std::printf("FAIL %s (实际=%s, 期望=%s)\n", name,
                    std::to_string(actual).c_str(), std::to_string(expected).c_str());
        g_failures++;
    }
}

static void check_eq_str(const std::string& actual, const std::string& expected, const char* name) {
    if(actual == expected) {
        std::printf("OK   %s\n", name);
    } else {
        std::printf("FAIL %s (实际=\"%s\", 期望=\"%s\")\n", name, actual.c_str(), expected.c_str());
        g_failures++;
    }
}

//////////////////////////////////////////////////////////////////////////
// 夹具：临时目录、读写、权限、残留临时文件枚举
//////////////////////////////////////////////////////////////////////////

static unsigned long current_pid() {
#if defined(_WIN32) || defined(_WIN64)
    return static_cast<unsigned long>(::GetCurrentProcessId());
#else
    return static_cast<unsigned long>(::getpid());
#endif
}

// 每个用例一个独立临时目录，唯一名 = 前缀 + 用例标签 + pid + 自增序号，
// 避免并发运行与历史残留互相干扰。
// 基目录按候选顺序「创建成功即用」：不能只信 temp_directory_path 的第一次返回——
// Git Bash 把 TMP/TEMP 设成 "/tmp"，MSVC 会当成当前盘根下的 C:\tmp，
// 非提权进程在那里建目录会被拒（CI 的 Windows 环境不会有这个问题，但本机必须能跑）。
static fs::path make_work_dir(const char* tag) {
    static int seq = 0;
    const std::string name = "g2c_writefile_" + std::string(tag) + "_"
                           + std::to_string(current_pid()) + "_" + std::to_string(++seq);

    std::vector<fs::path> bases;
    std::error_code ec;
    if(auto t = fs::temp_directory_path(ec); !ec && !t.empty()) {
        bases.push_back(t);
    }
    if(auto cwd = fs::current_path(ec); !ec && !cwd.empty()) {
        bases.push_back(cwd);
    }
    bases.emplace_back("g2c_writefile_scratch");   // 兜底：当前目录下的相对路径

    for(const fs::path& base : bases) {
        const fs::path dir = base / name;
        std::error_code rec;
        fs::remove_all(dir, rec);   // 清掉同名历史目录
        std::error_code crec;
        fs::create_directories(dir, crec);
        std::error_code dec;
        if(!crec && fs::is_directory(dir, dec)) {
            check(true, "临时工作目录创建成功");
            return dir;
        }
    }
    check(false, "临时工作目录创建成功 (所有候选基目录都不可写)");
    return {};
}

// 绕开被测实现写入初始内容（夹具不依赖 WriteFile 自身，否则失败无法归因）
static bool seed_file(const fs::path& p, const std::string& content) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    return static_cast<bool>(out);
}

static std::string read_all(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string{ std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>{} };
}

// 生产实现的临时名固定为 "<目标>.tmp-<pid>-<seq>"，按 ".tmp-" 枚举而不是只看条目总数
static std::vector<std::string> list_write_temps(const fs::path& dir) {
    std::vector<std::string> out;
    std::error_code ec;
    for(fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
        !ec && it != end; it.increment(ec)) {
        std::error_code fec;
        if(!it->is_regular_file(fec) || fec) {
            continue;
        }
        const std::string name = it->path().filename().string();
        if(name.find(".tmp-") != std::string::npos) {
            out.push_back(name);
        }
    }
    return out;
}

static void check_no_write_temps(const fs::path& dir, const char* name) {
    const std::vector<std::string> left = list_write_temps(dir);
    if(left.empty()) {
        std::printf("OK   %s\n", name);
        return;
    }
    std::string joined;
    for(const std::string& n : left) {
        joined += n;
        joined += " ";
    }
    std::printf("FAIL %s (残留 %d 个: %s)\n", name, static_cast<int>(left.size()), joined.c_str());
    g_failures++;
}

// 去掉只读位，否则 Windows 上 remove_all 会因为 FILE_ATTRIBUTE_READONLY 失败
static void relax_attributes(const fs::path& p) {
#if defined(_WIN32) || defined(_WIN64)
    const DWORD attr = ::GetFileAttributesW(p.c_str());
    if(attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_READONLY) != 0) {
        ::SetFileAttributesW(p.c_str(), attr & ~FILE_ATTRIBUTE_READONLY);
    }
#else
    std::error_code ec;
    fs::permissions(p, fs::perms::owner_all | fs::perms::group_read | fs::perms::others_read,
                    fs::perm_options::replace, ec);
#endif
}

// 目录本身也要恢复可写（POSIX 用例里会把它置为不可写）
static void cleanup_work_dir(const fs::path& dir) {
    std::error_code ec;
    if(dir.empty() || !fs::exists(dir, ec) || ec) {
        return;
    }
    for(fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
        !ec && it != end; it.increment(ec)) {
        relax_attributes(it->path());
    }
    relax_attributes(dir);
    fs::remove_all(dir, ec);
    check(!ec, "清理临时目录");
}

// 把"目标不可写"设置成当前平台真正能阻断替换的形态
static void make_target_readonly(const fs::path& p, bool readonly) {
#if defined(_WIN32) || defined(_WIN64)
    const DWORD attr = ::GetFileAttributesW(p.c_str());
    check(attr != INVALID_FILE_ATTRIBUTES, "读取目标文件属性");
    const DWORD want = readonly ? (attr | FILE_ATTRIBUTE_READONLY) : (attr & ~FILE_ATTRIBUTE_READONLY);
    check(::SetFileAttributesW(p.c_str(), want) != 0,
          readonly ? "目标已置为只读" : "目标只读位已清除");
#else
    std::error_code ec;
    const fs::perms want = readonly
        ? (fs::perms::owner_read | fs::perms::group_read | fs::perms::others_read)
        : (fs::perms::owner_all | fs::perms::group_read | fs::perms::others_read);
    fs::permissions(p, want, fs::perm_options::replace, ec);
    check(!ec, readonly ? "目标已去掉写权限" : "目标写权限已恢复");
#endif
}

#if !defined(_WIN32) && !defined(_WIN64)
// POSIX 的 rename(2) 只看父目录是否可写，目标自身的权限位不影响替换，
// 因此等价于 Windows "只读目标" 的失败场景要靠父目录不可写来构造。
static void make_dir_unwritable(const fs::path& dir, bool writable) {
    std::error_code ec;
    const fs::perms want = writable
        ? (fs::perms::owner_all | fs::perms::group_read | fs::perms::others_read)
        : (fs::perms::owner_read | fs::perms::owner_exec | fs::perms::group_read | fs::perms::others_read);
    fs::permissions(dir, want, fs::perm_options::replace, ec);
    check(!ec, writable ? "临时目录已恢复可写" : "临时目录已置为不可写");
}

static bool running_as_root() {
    return ::geteuid() == 0;
}
#endif

// 带 NUL、非 ASCII 字节与 4KB 填充：断言"逐字节一致"而不是"看起来一样"
static std::string probe_content() {
    std::string s = "renderer.js \xe6\x96\xb0\xe5\x86\x85\xe5\xae\xb9\n";   // "新内容" UTF-8
    s.push_back('\0');
    s.push_back(static_cast<char>(0xC3));
    s.push_back(static_cast<char>(0xA9));
    s.append(4096, 'x');
    return s;
}

//////////////////////////////////////////////////////////////////////////
// 用例 1：目标已存在且有内容 -> 完整替换，且不留临时文件
//////////////////////////////////////////////////////////////////////////

static void test_normal_replace() {
    std::printf("\n[正常替换]\n");

    const fs::path dir = make_work_dir("normal");
    const fs::path target = dir / "renderer.js";
    const std::string original = "OLD-CONTENT";
    const std::string fresh = probe_content();

    check(seed_file(target, original), "夹具写入初始内容");

    const bool ok = utils::WriteFile(target, fresh);
    check(ok, "WriteFile 对已存在目标返回 true");
    check_eq_str(read_all(target), fresh, "目标内容被完整替换（逐字节一致，含 NUL 与非 ASCII）");
    std::error_code fec;
    const auto size = static_cast<long long>(fs::file_size(target, fec));
    check(!fec, "替换后可读取文件大小");
    check_eq<long long>(size, static_cast<long long>(fresh.size()),
                        "替换后文件大小与内容长度一致");
    check_no_write_temps(dir, "目录内无 .tmp- 残留临时文件");

    // 同一目标连续写两次：临时名带 pid + 自增 seq，第二次的临时文件不会撞上第一次
    check(utils::WriteFile(target, std::string("SECOND")), "同一目标第二次写入成功");
    check_eq_str(read_all(target), "SECOND", "第二次写入覆盖第一次");
    check_no_write_temps(dir, "多次写入后仍无 .tmp- 残留");

    cleanup_work_dir(dir);
}

//////////////////////////////////////////////////////////////////////////
// 用例 2：目标不存在 -> 创建成功
//////////////////////////////////////////////////////////////////////////

static void test_target_missing() {
    std::printf("\n[目标不存在]\n");

    const fs::path dir = make_work_dir("missing");
    const fs::path target = dir / "not_there.js";

    std::error_code ec;
    check(!fs::exists(target, ec), "前置条件：目标文件不存在");

    const std::string fresh = probe_content();
    const bool ok = utils::WriteFile(target, fresh);
    check(ok, "WriteFile 对不存在目标返回 true");
    check(fs::exists(target), "目标文件已创建");
    check_eq_str(read_all(target), fresh, "新建文件内容逐字节一致");
    check_no_write_temps(dir, "新建目标后无 .tmp- 残留");

    cleanup_work_dir(dir);
}

//////////////////////////////////////////////////////////////////////////
// 用例 3：目标只读 -> 返回 false，原内容保持不变
//////////////////////////////////////////////////////////////////////////

static void test_readonly_target() {
    std::printf("\n[目标只读]\n");

    const fs::path dir = make_work_dir("readonly");
    const fs::path target = dir / "renderer.js";
    const std::string original = "ORIGINAL-READONLY";
    const std::string fresh = "NEW-CONTENT-MUST-NOT-APPEAR";

    check(seed_file(target, original), "夹具写入初始内容");

#if defined(_WIN32) || defined(_WIN64)
    // Windows：MoveFileExW(MOVEFILE_REPLACE_EXISTING) 替换只读目标会得到 ERROR_ACCESS_DENIED
    make_target_readonly(target, true);

    const bool ok = utils::WriteFile(target, fresh);
    check(!ok, "只读目标时 WriteFile 返回 false");
    check_eq_str(read_all(target), original, "只读目标原内容逐字节保持不变");
    check_no_write_temps(dir, "只读分支未残留 .tmp- 临时文件");

    make_target_readonly(target, false);
    check(utils::WriteFile(target, fresh), "解除只读后可正常替换");
    check_eq_str(read_all(target), fresh, "解除只读后内容确实更新");
    check_no_write_temps(dir, "恢复分支无 .tmp- 残留");
#else
    if(running_as_root()) {
        std::printf("SKIP 权限位用例（root 下 chmod 不生效，断言无意义）\n");
        cleanup_work_dir(dir);
        return;
    }

    // 3.1 仅目标不可写：POSIX 的 rename 只受父目录权限约束，替换仍会成功。
    //     这里不断言成功或失败（那是平台语义而非本仓库的约定），只断言不变量：
    //     内容必须完整（新的或旧的，绝不半截）且没有临时文件残留。
    make_target_readonly(target, true);
    const bool ok_file_only = utils::WriteFile(target, fresh);
    const std::string after_file_only = read_all(target);
    std::printf("NOTE POSIX 下仅目标不可写时 WriteFile=%s（rename 不看目标权限位）\n",
                ok_file_only ? "true" : "false");
    check(after_file_only == fresh || after_file_only == original,
          "仅目标不可写时内容仍是完整的旧内容或新内容");
    check_no_write_temps(dir, "仅目标不可写分支无 .tmp- 残留");
    make_target_readonly(target, false);

    // 3.2 父目录不可写（等价于 Windows 只读目录里的安装文件）：必须失败且原样保留
    check(seed_file(target, original), "夹具重新写入初始内容");
    make_dir_unwritable(dir, false);
    const bool ok_dir = utils::WriteFile(target, fresh);
    make_dir_unwritable(dir, true);

    check(!ok_dir, "目录不可写时 WriteFile 返回 false");
    check_eq_str(read_all(target), original, "目录不可写时原内容逐字节保持不变");
    check_no_write_temps(dir, "目录不可写分支未残留 .tmp- 临时文件");
#endif

    cleanup_work_dir(dir);
}

//////////////////////////////////////////////////////////////////////////
// 用例 4（重点）：目标被其他进程的句柄占用 —— issue #55 的真实场景
//   Windows 才有"共享模式"概念：对方 CreateFileW 不带 FILE_SHARE_DELETE 时，
//   本进程即使有目录写权限也无法把临时文件改名覆盖过去。
//   POSIX 的 rename(2) 不受"文件被打开"影响，该场景不存在，直接 SKIP。
//////////////////////////////////////////////////////////////////////////

static void test_locked_target() {
    std::printf("\n[目标被句柄占用 / issue #55]\n");

#if defined(_WIN32) || defined(_WIN64)
    const fs::path dir = make_work_dir("locked");
    const fs::path target = dir / "renderer.js";
    const std::string original = "ORIGINAL-LOCKED-BY-NOTEPAD";
    const std::string fresh = "NEW-CONTENT-MUST-NOT-APPEAR";

    check(seed_file(target, original), "夹具写入初始内容");

    // 模拟 notepad--：以 GENERIC_READ + 仅 FILE_SHARE_READ 打开且**不关闭句柄**
    // （刻意不含 FILE_SHARE_DELETE，于是任何删除/改名都会失败）
    HANDLE h = ::CreateFileW(target.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if(h == INVALID_HANDLE_VALUE) {
        check(false, "CreateFileW 以不含 FILE_SHARE_DELETE 的共享模式占用目标");
        cleanup_work_dir(dir);
        return;
    }
    check(true, "CreateFileW 以不含 FILE_SHARE_DELETE 的共享模式占用目标");

    const auto t0 = std::chrono::steady_clock::now();
    const bool ok = utils::WriteFile(target, fresh);
    const long long elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();

    check(!ok, "目标被占用时 WriteFile 返回 false");
    check_eq_str(read_all(target), original, "目标被占用时原内容逐字节保持不变");
    check_no_write_temps(dir, "占用分支未残留 .tmp- 临时文件");
    // 占用分支会走有界重试（最多 3 次 × 200ms），上限给足余量只防"无界重试"回归
    check(elapsed_ms < 5000, "占用分支在 5 秒内返回（重试有界，未失控）");
    std::printf("NOTE 占用分支耗时 %lld ms\n", elapsed_ms);

    ::CloseHandle(h);
    check(true, "占用句柄已释放");

    // 夹具自证：失败确实由占用引起，而不是环境问题
    check(utils::WriteFile(target, fresh), "句柄释放后再次 WriteFile 成功");
    check_eq_str(read_all(target), fresh, "句柄释放后内容确实被替换");
    check_no_write_temps(dir, "释放句柄后无 .tmp- 残留");

    cleanup_work_dir(dir);
#else
    std::printf("SKIP 目标被句柄占用（POSIX 无文件共享模式，rename(2) 不受占用影响，场景不存在）\n");
#endif
}

//////////////////////////////////////////////////////////////////////////

int main() {
    std::printf("=== GitHubDesktop2Chinese 文件写入(原子替换)回归测试 ===\n");
    std::printf("FILEVERSION = %s\n", FILEVERSION);

    // 失败分支本身会打 spdlog::error/warn（含中文与系统错误文本）。
    // 关掉日志：一是避免噪音，二是防止日志文本意外命中 CTest 的 FAIL_REGULAR_EXPRESSION。
    spdlog::set_level(spdlog::level::off);

    test_normal_replace();
    test_target_missing();
    test_readonly_target();
    test_locked_target();

    std::printf("\n=== 测试结束 ===\n");
    if(g_failures > 0) {
        std::printf("FAILED: %d 个用例失败\n", g_failures);
        return 1;
    }
    std::printf("ALL PASS\n");
    return 0;
}
