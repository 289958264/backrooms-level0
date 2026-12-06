#include "PathUtil.h"

#include <filesystem>
#include <stdexcept>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace br {

std::string executableDir()
{
#if defined(_WIN32)
    char buf[MAX_PATH * 4] = {0};
    DWORD n = GetModuleFileNameA(nullptr, buf, static_cast<DWORD>(sizeof(buf)));
    if (n > 0) {
        fs::path p(std::string(buf, n));
        return p.parent_path().string() + std::string(1, fs::path::preferred_separator);
    }
#endif
    return std::string();
}

static std::vector<fs::path> candidateRoots()
{
    std::vector<fs::path> roots;
    std::error_code ec;
    fs::path cwd = fs::current_path(ec);
    if (!ec) roots.push_back(cwd);

    std::string exe = executableDir();
    if (!exe.empty()) {
        fs::path base(exe);
        roots.push_back(base);
        roots.push_back(base / "..");
        roots.push_back(base / "../..");
        roots.push_back(base / "../../..");
    }
    return roots;
}

std::string findResource(const std::string& rel)
{
    std::error_code ec;
    for (const fs::path& root : candidateRoots()) {
        fs::path p = root / fs::path(rel);
        if (fs::exists(p, ec) && fs::is_regular_file(p, ec)) {
            fs::path abs = fs::absolute(p, ec);
            return ec ? p.string() : abs.string();
        }
    }
    return std::string();
}

std::string requireResource(const std::string& rel)
{
    std::string p = findResource(rel);
    if (p.empty()) {
        throw std::runtime_error(
            "找不到资源文件: " + rel +
            "\n请确保 shaders/ 目录与可执行文件位于同一级 (或上一级) 目录。");
    }
    return p;
}

}  // namespace br