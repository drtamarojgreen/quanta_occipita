#include "sdd.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace Sorrel::Sdd;
namespace fs = std::filesystem;

namespace {

std::string readAll(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return "";
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string lowerStr(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool isIgnoredDir(const std::string& name) {
    static const std::set<std::string> ignored = {
        ".git", ".hg", ".svn", "build", "dist", "out", "target",
        "node_modules", ".venv", "venv", "__pycache__", ".cache"
    };
    return ignored.count(name) > 0;
}

fs::path resolveRepoPath(const Context& ctx, const std::string& rel) {
    if (rel == "." || rel.empty()) return ctx.repoRoot();
    return ctx.repoRoot() / fs::path(rel);
}

} // namespace

// ---------------------------------------------------------------- Structural repository cards

SDD_CARD(repo_path_exists) {
    const fs::path target = resolveRepoPath(ctx, ctx.given("Path"));
    std::error_code ec;
    const bool exists = fs::exists(target, ec);
    std::string kind = "missing";
    if (exists) {
        if (fs::is_directory(target, ec)) kind = "dir";
        else if (fs::is_regular_file(target, ec)) kind = "file";
        else kind = "other";
    }
    ctx.actual("Exists", exists);
    ctx.actual("Kind", kind);
}

SDD_CARD(repo_file_nonempty) {
    const fs::path target = resolveRepoPath(ctx, ctx.given("Path"));
    std::error_code ec;
    const bool exists = fs::is_regular_file(target, ec);
    const bool nonempty = exists && fs::file_size(target, ec) > 0;
    ctx.actual("Exists", exists);
    ctx.actual("NonEmpty", nonempty);
}

SDD_CARD(repo_file_contains) {
    const fs::path target = resolveRepoPath(ctx, ctx.given("Path"));
    const std::string needle = ctx.given("Needle");
    const std::string content = readAll(target);
    ctx.actual("Contains", !content.empty() && content.find(needle) != std::string::npos);
}

SDD_CARD(repo_dir_has_extension) {
    const fs::path dir = resolveRepoPath(ctx, ctx.given("Dir"));
    const std::string wantExt = lowerStr(ctx.given("Extension"));
    bool found = false;
    std::error_code ec;
    if (fs::exists(dir, ec) && fs::is_directory(dir, ec)) {
        for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec)) {
            if (ec) { ec.clear(); continue; }
            if (it->is_directory(ec)) {
                if (isIgnoredDir(it->path().filename().string())) it.disable_recursion_pending();
                continue;
            }
            if (it->is_regular_file(ec) && lowerStr(it->path().extension().string()) == wantExt) {
                found = true;
                break;
            }
        }
    }
    ctx.actual("HasMatches", found);
}

SDD_CARD(repo_header_guard) {
    const fs::path target = resolveRepoPath(ctx, ctx.given("Path"));
    const std::string content = readAll(target);
    bool hasPragmaOnce = false;
    bool hasIfndef = false;
    bool hasDefine = false;
    std::istringstream lines(content);
    std::string line;
    std::regex pragmaRe(R"(^\s*#\s*pragma\s+once\b)");
    std::regex ifndefRe(R"(^\s*#\s*ifndef\s+[A-Za-z_][A-Za-z0-9_]*)");
    std::regex defineRe(R"(^\s*#\s*define\s+[A-Za-z_][A-Za-z0-9_]*)");
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!hasPragmaOnce && std::regex_search(line, pragmaRe)) hasPragmaOnce = true;
        if (!hasIfndef && std::regex_search(line, ifndefRe)) hasIfndef = true;
        if (hasIfndef && !hasDefine && std::regex_search(line, defineRe)) hasDefine = true;
    }
    std::string style = "none";
    if (hasPragmaOnce) style = "pragma_once";
    else if (hasIfndef && hasDefine) style = "ifndef";
    ctx.actual("HasGuard", style != "none");
    ctx.actual("GuardStyle", style);
}

SDD_CARD(repo_virtual_destructor) {
    const fs::path target = resolveRepoPath(ctx, ctx.given("Path"));
    const std::string cls = ctx.given("ClassName");
    const std::string content = readAll(target);
    bool found = false;
    try {
        std::regex re("^\\s*virtual\\s+~\\s*" + cls + "\\s*\\(\\s*\\)");
        std::istringstream lines(content);
        std::string line;
        while (std::getline(lines, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (std::regex_search(line, re)) {
                found = true;
                break;
            }
        }
    } catch (...) {
        found = false;
    }
    ctx.actual("HasVirtualDestructor", found);
}

SDD_CARD(repo_pimpl_idiom) {
    const fs::path target = resolveRepoPath(ctx, ctx.given("Path"));
    const std::string content = readAll(target);
    bool hasImpl = false;
    bool hasUniquePtr = false;
    std::istringstream lines(content);
    std::string line;
    std::regex implRe(R"(^\s*struct\s+Impl\s*;)");
    std::regex uptrRe(R"(^\s*std::unique_ptr\s*<\s*Impl\s*>)");
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!hasImpl && std::regex_search(line, implRe)) hasImpl = true;
        if (!hasUniquePtr && std::regex_search(line, uptrRe)) hasUniquePtr = true;
    }
    ctx.actual("HasImplStruct", hasImpl);
    ctx.actual("HasUniquePtrImpl", hasUniquePtr);
}

SDD_CARD(repo_makefile_target) {
    const fs::path target = resolveRepoPath(ctx, ctx.given("Path"));
    const std::string want = ctx.given("Target");
    std::ifstream in(target);
    std::string line;
    bool found = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind(want + ":", 0) == 0 && (line.size() == want.size() + 1 || line[want.size() + 1] != '=')) {
            found = true;
            break;
        }
    }
    ctx.actual("HasTarget", found);
}

SDD_CARD(repo_doc_section) {
    const fs::path target = resolveRepoPath(ctx, ctx.given("Path"));
    const std::string heading = ctx.given("Heading");
    std::ifstream in(target);
    std::string line;
    bool found = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("## ", 0) == 0) {
            std::string h = line.substr(3);
            while (!h.empty() && (h.back() == ' ' || h.back() == '\t')) h.pop_back();
            if (h == heading) {
                found = true;
                break;
            }
        }
    }
    ctx.actual("HasSection", found);
}

SDD_CARD(repo_json_has_key) {
    const fs::path target = resolveRepoPath(ctx, ctx.given("Path"));
    const std::string key = ctx.given("Key");
    const std::string content = readAll(target);
    const std::string pattern = "\"" + key + "\"";
    ctx.actual("HasKey", content.find(pattern) != std::string::npos);
}

SDD_CARD(repo_yaml_has_key) {
    const fs::path target = resolveRepoPath(ctx, ctx.given("Path"));
    const std::string key = ctx.given("Key");
    std::ifstream in(target);
    std::string line;
    bool found = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t pos = line.find_first_not_of(" \t");
        if (pos == std::string::npos || line[pos] == '#') continue;
        if (line.compare(pos, key.size() + 1, key + ":") == 0) {
            found = true;
            break;
        }
    }
    ctx.actual("HasKey", found);
}

SDD_CARD(repo_no_forbidden_files) {
    const fs::path dir = resolveRepoPath(ctx, ctx.given("Dir"));
    const auto forbiddenVec = splitList(ctx.given("ForbiddenExtensions"));
    std::set<std::string> forbidden;
    for (const auto& e : forbiddenVec) forbidden.insert(lowerStr(e));

    size_t count = 0;
    std::error_code ec;
    if (fs::exists(dir, ec) && fs::is_directory(dir, ec)) {
        for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec)) {
            if (ec) { ec.clear(); continue; }
            if (it->is_directory(ec)) {
                if (isIgnoredDir(it->path().filename().string())) it.disable_recursion_pending();
                continue;
            }
            if (it->is_regular_file(ec) && forbidden.count(lowerStr(it->path().extension().string()))) {
                ++count;
            }
        }
    }
    ctx.actual("ForbiddenCount", count);
}

SDD_CARD(repo_boundary_no_match) {
    const fs::path dir = resolveRepoPath(ctx, ctx.given("Dir"));
    const std::string pattern = ctx.given("Pattern");
    const auto allowedVec = splitList(ctx.given("AllowedFiles"));
    std::set<std::string> allowed(allowedVec.begin(), allowedVec.end());

    size_t violations = 0;
    std::regex re(pattern);
    std::error_code ec;
    if (fs::exists(dir, ec) && fs::is_directory(dir, ec)) {
        for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec)) {
            if (ec) { ec.clear(); continue; }
            if (it->is_directory(ec)) {
                if (isIgnoredDir(it->path().filename().string())) it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file(ec)) continue;
            const std::string rel = fs::relative(it->path(), ctx.repoRoot(), ec).generic_string();
            if (allowed.count(rel)) continue;
            std::ifstream in(it->path());
            std::string line;
            while (std::getline(in, line)) {
                if (std::regex_search(line, re)) {
                    ++violations;
                    break;
                }
            }
        }
    }
    ctx.actual("ViolationCount", violations);
}

SDD_CARD(repo_path_traversal_safe) {
    const std::string candidate = ctx.given("CandidatePath");
    const fs::path root = ctx.repoRoot().lexically_normal();
    const fs::path resolved = (root / fs::path(candidate)).lexically_normal();
    const fs::path rel = resolved.lexically_relative(root);
    const std::string relStr = rel.generic_string();
    const bool escapes = relStr.empty() || relStr == ".." || relStr.rfind("../", 0) == 0 || fs::path(candidate).is_absolute();
    ctx.actual("EscapesRoot", escapes);
}

// ---------------------------------------------------------------- For the harness's own self-test

SDD_CARD(selftest_reports) { ctx.actual("Value", ctx.given("Input")); }
SDD_CARD(selftest_nothing) { (void)ctx; }
SDD_CARD(selftest_crash) {
    ctx.actual("Value", "reached");
    std::abort();
}
SDD_CARD(selftest_segfault) {
    ctx.actual("Value", "reached");
    volatile int* null = nullptr;
    *null = 1;
}
SDD_CARD(selftest_hang) {
    ctx.actual("Value", "reached");
    for (;;) std::this_thread::sleep_for(std::chrono::seconds(1));
}
SDD_CARD(selftest_throw) {
    ctx.actual("Value", "reached");
    throw std::runtime_error("deliberate");
}
SDD_CARD(selftest_exit) {
    ctx.actual("Value", "reached");
    std::exit(0);
}
SDD_CARD(selftest_stray_file) {
    std::ofstream("left_behind.txt") << "x";
    ctx.actual("Value", fs::exists("left_behind.txt"));
    ctx.actual("Isolated", ctx.given("Marker"));
}
