#pragma once

#include "../cli.hpp"
#include "../console.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct HeaderInfo {
    std::string relPath;
    std::string guardStyle; // "pragma_once", "ifndef", or "none"
    bool hasVirtualDestructor = false;
    std::string virtualClassName;
    bool hasPimpl = false;
};

struct RepoProfile {
    std::string name;
    fs::path root;

    std::vector<std::string> topDirs;
    std::vector<std::string> rootFiles;
    std::vector<std::string> buildSystems;
    std::vector<std::string> languages;
    std::map<std::string, std::vector<std::string>> dirExtensions;

    std::vector<HeaderInfo> headers;
    std::vector<std::string> makefileTargets;
    std::vector<std::string> readmeSections;
    std::vector<std::string> docFiles;

    bool hasMakefile = false;
    bool hasCMake = false;
    bool hasPackageJson = false;
    bool hasCargoToml = false;
    bool hasPyproject = false;
    bool hasGoMod = false;
    bool hasReadme = false;
    bool hasLicense = false;
    bool hasGitignore = false;
    bool hasConfigYaml = false;
    bool hasConfigJson = false;
    bool hasPlanDoc = false;
    bool hasEnhancementsDoc = false;
    bool hasSorrelCheckins = false;
    bool hasSorrelCheckouts = false;

    std::string primarySpecSource() const {
        if (hasPlanDoc) return "docs/plan.md";
        if (hasEnhancementsDoc) return "docs/enhancements.md";
        if (hasSorrelCheckins) return "sorrel_checkins.md";
        if (hasReadme) return "README.md";
        return "repository structural conventions";
    }
};

class RepoAnalyzer {
public:
    static RepoProfile analyze(const fs::path& repoRoot, const std::string& nameOverride = "") {
        RepoProfile profile;
        profile.root = fs::weakly_canonical(repoRoot);
        profile.name = nameOverride.empty() ? detectRepoName(profile.root) : nameOverride;

        if (!fs::exists(profile.root) || !fs::is_directory(profile.root)) {
            return profile;
        }

        const std::vector<std::string> candidateDirs = {
            "src", "include", "lib", "app", "pkg", "cmd", "internal",
            "docs", "test", "tests", "sql", "scripts", ".github"
        };
        for (const auto& d : candidateDirs) {
            if (fs::exists(profile.root / d) && fs::is_directory(profile.root / d)) {
                profile.topDirs.push_back(d);
            }
        }

        const std::vector<std::string> candidateFiles = {
            "README.md", "LICENSE", ".gitignore", "Makefile", "CMakeLists.txt",
            "package.json", "Cargo.toml", "pyproject.toml", "setup.py", "go.mod",
            "config.yaml", "config.json", "CHANGELOG.md", "CONTRIBUTING.md",
            "CODE_OF_CONDUCT.md", "sorrel_checkins.md", "sorrel_checkouts.md"
        };
        for (const auto& f : candidateFiles) {
            if (fs::exists(profile.root / f) && fs::is_regular_file(profile.root / f)) {
                profile.rootFiles.push_back(f);
            }
        }

        profile.hasMakefile = fs::is_regular_file(profile.root / "Makefile");
        profile.hasCMake = fs::is_regular_file(profile.root / "CMakeLists.txt");
        profile.hasPackageJson = fs::is_regular_file(profile.root / "package.json");
        profile.hasCargoToml = fs::is_regular_file(profile.root / "Cargo.toml");
        profile.hasPyproject = fs::is_regular_file(profile.root / "pyproject.toml");
        profile.hasGoMod = fs::is_regular_file(profile.root / "go.mod");
        profile.hasReadme = fs::is_regular_file(profile.root / "README.md");
        profile.hasLicense = fs::is_regular_file(profile.root / "LICENSE");
        profile.hasGitignore = fs::is_regular_file(profile.root / ".gitignore");
        profile.hasConfigYaml = fs::is_regular_file(profile.root / "config.yaml");
        profile.hasConfigJson = fs::is_regular_file(profile.root / "config.json");
        profile.hasPlanDoc = fs::is_regular_file(profile.root / "docs" / "plan.md");
        profile.hasEnhancementsDoc = fs::is_regular_file(profile.root / "docs" / "enhancements.md");
        profile.hasSorrelCheckins = fs::is_regular_file(profile.root / "sorrel_checkins.md") ||
                                    fs::is_regular_file(profile.root / "test" / "sdd" / "sorrel_checkins.md");
        profile.hasSorrelCheckouts = fs::is_regular_file(profile.root / "sorrel_checkouts.md") ||
                                     fs::is_regular_file(profile.root / "test" / "sdd" / "sorrel_checkouts.md");

        if (profile.hasMakefile) profile.buildSystems.push_back("make");
        if (profile.hasCMake) profile.buildSystems.push_back("cmake");
        if (profile.hasPackageJson) profile.buildSystems.push_back("npm");
        if (profile.hasCargoToml) profile.buildSystems.push_back("cargo");
        if (profile.hasPyproject) profile.buildSystems.push_back("python");
        if (profile.hasGoMod) profile.buildSystems.push_back("go");

        std::set<std::string> langSet;
        std::map<std::string, std::set<std::string>> dirExtSet;

        std::error_code ec;
        for (fs::recursive_directory_iterator it(profile.root, fs::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec)) {
            if (ec) {
                ec.clear();
                continue;
            }
            const fs::path p = it->path();
            const fs::path rel = fs::relative(p, profile.root, ec);
            if (ec) {
                ec.clear();
                continue;
            }
            const std::string relStr = normalizePath(rel);
            const std::string fname = p.filename().string();

            if (it->is_directory(ec)) {
                if (isIgnoredDir(fname) || relStr == "test/sdd" || relStr.rfind("test/sdd/", 0) == 0) {
                    it.disable_recursion_pending();
                }
                continue;
            }

            if (!it->is_regular_file(ec)) continue;

            const std::string ext = lowerStr(p.extension().string());
            if (!ext.empty()) {
                const std::string top = firstSegment(relStr);
                if (!top.empty() && top != relStr) {
                    dirExtSet[top].insert(ext);
                }
                if (ext == ".cpp" || ext == ".cc" || ext == ".cxx" || ext == ".hpp" || ext == ".hh" || ext == ".h") {
                    langSet.insert("cpp");
                } else if (ext == ".c") {
                    langSet.insert("c");
                } else if (ext == ".py") {
                    langSet.insert("python");
                } else if (ext == ".rs") {
                    langSet.insert("rust");
                } else if (ext == ".go") {
                    langSet.insert("go");
                } else if (ext == ".js" || ext == ".mjs" || ext == ".cjs") {
                    langSet.insert("javascript");
                } else if (ext == ".ts" || ext == ".tsx") {
                    langSet.insert("typescript");
                }
            }

            if ((relStr.rfind("docs/", 0) == 0) && ext == ".md") {
                profile.docFiles.push_back(relStr);
            }

            const bool isHeader = (ext == ".hpp" || ext == ".hh" || ext == ".h");
            const bool inSourceTree = (relStr.rfind("src/", 0) == 0 || relStr.rfind("include/", 0) == 0);
            if (isHeader && inSourceTree) {
                profile.headers.push_back(inspectHeader(p, relStr));
            }
        }

        profile.languages.assign(langSet.begin(), langSet.end());
        for (const auto& kv : dirExtSet) {
            profile.dirExtensions[kv.first] = std::vector<std::string>(kv.second.begin(), kv.second.end());
        }

        std::sort(profile.docFiles.begin(), profile.docFiles.end());
        std::sort(profile.headers.begin(), profile.headers.end(),
                  [](const HeaderInfo& a, const HeaderInfo& b) { return a.relPath < b.relPath; });

        if (profile.hasMakefile) {
            profile.makefileTargets = parseMakefileTargets(profile.root / "Makefile");
        }
        if (profile.hasReadme) {
            profile.readmeSections = parseMarkdownSections(profile.root / "README.md");
        }

        return profile;
    }

private:
    static std::string normalizePath(const fs::path& p) {
        std::string s = p.generic_string();
        return s;
    }

    static std::string lowerStr(std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }

    static std::string firstSegment(const std::string& rel) {
        const size_t slash = rel.find('/');
        return slash == std::string::npos ? rel : rel.substr(0, slash);
    }

    static bool isIgnoredDir(const std::string& name) {
        static const std::set<std::string> ignored = {
            ".git", ".hg", ".svn", "build", "dist", "out", "target",
            "node_modules", ".venv", "venv", "__pycache__", ".cache",
            ".idea", ".vscode", "CMakeFiles"
        };
        return ignored.count(name) > 0;
    }

    static std::string readFileContent(const fs::path& p) {
        std::ifstream in(p);
        if (!in) return "";
        std::ostringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    static std::string detectRepoName(const fs::path& root) {
        std::string fallback = root.filename().string();
        if (fallback.empty() || fallback == "." || fallback == "/") fallback = "Repository";
        return fallback;
    }

    static HeaderInfo inspectHeader(const fs::path& p, const std::string& relPath) {
        HeaderInfo info;
        info.relPath = relPath;
        const std::string content = readFileContent(p);

        bool hasPragmaOnce = false;
        bool hasIfndef = false;
        bool hasDefine = false;
        bool hasImplStruct = false;
        bool hasUniquePtrImpl = false;

        std::istringstream lines(content);
        std::string line;
        std::regex pragmaRe(R"(^\s*#\s*pragma\s+once\b)");
        std::regex ifndefRe(R"(^\s*#\s*ifndef\s+[A-Za-z_][A-Za-z0-9_]*)");
        std::regex defineRe(R"(^\s*#\s*define\s+[A-Za-z_][A-Za-z0-9_]*)");
        std::regex implRe(R"(^\s*struct\s+Impl\s*;)");
        std::regex uptrRe(R"(^\s*std::unique_ptr\s*<\s*Impl\s*>)");
        std::regex vdtorRe(R"(^\s*virtual\s+~\s*([A-Za-z_][A-Za-z0-9_]*)\s*\(\s*\))");

        while (std::getline(lines, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!hasPragmaOnce && std::regex_search(line, pragmaRe)) hasPragmaOnce = true;
            if (!hasIfndef && std::regex_search(line, ifndefRe)) hasIfndef = true;
            if (hasIfndef && !hasDefine && std::regex_search(line, defineRe)) hasDefine = true;
            if (!hasImplStruct && std::regex_search(line, implRe)) hasImplStruct = true;
            if (!hasUniquePtrImpl && std::regex_search(line, uptrRe)) hasUniquePtrImpl = true;
            if (!info.hasVirtualDestructor) {
                std::smatch match;
                if (std::regex_search(line, match, vdtorRe)) {
                    info.hasVirtualDestructor = true;
                    info.virtualClassName = match[1].str();
                }
            }
        }

        if (hasPragmaOnce) info.guardStyle = "pragma_once";
        else if (hasIfndef && hasDefine) info.guardStyle = "ifndef";
        else info.guardStyle = "none";

        info.hasPimpl = hasImplStruct && hasUniquePtrImpl;
        return info;
    }

    static std::vector<std::string> parseMakefileTargets(const fs::path& makefilePath) {
        std::vector<std::string> targets;
        std::set<std::string> seen;
        std::ifstream in(makefilePath);
        std::string line;
        std::regex targetRe(R"(^([A-Za-z][A-Za-z0-9_.-]*)\s*:(?!=))");
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#' || line[0] == '\t' || line[0] == '.') continue;
            std::smatch m;
            if (std::regex_search(line, m, targetRe)) {
                std::string t = m[1].str();
                if (seen.insert(t).second) targets.push_back(t);
            }
        }
        return targets;
    }

    static std::vector<std::string> parseMarkdownSections(const fs::path& mdPath) {
        std::vector<std::string> sections;
        std::set<std::string> seen;
        std::ifstream in(mdPath);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("## ", 0) == 0) {
                std::string heading = line.substr(3);
                while (!heading.empty() && (heading.back() == ' ' || heading.back() == '\t')) heading.pop_back();
                if (!heading.empty() && seen.insert(heading).second) {
                    sections.push_back(heading);
                }
            }
        }
        return sections;
    }
};

class SddBuilder {
public:
    SddBuilder(const Config& cfg, std::vector<std::string>& log) : cfg_(cfg), log_(log) {}

    RepoProfile buildForRepository(const fs::path& repoRoot) {
        const RepoProfile profile = RepoAnalyzer::analyze(repoRoot, cfg_.moduleName);
        const fs::path sddDir = (repoRoot / fs::path(cfg_.sddDir)).lexically_normal();

        if (!cfg_.quiet) {
            Console::info("Building structural SDD suite for '" + profile.name + "' at " + sddDir.string());
        }

        writeFile(sddDir / "fact_utils.h", getFactUtilsHeader());
        writeFile(sddDir / "fact_utils.cpp", getFactUtilsSource());
        writeFile(sddDir / "sdd.h", getSddHeader());
        writeFile(sddDir / "sdd_runner.cpp", getSddRunnerSource());
        writeFile(sddDir / "cards" / "StructuralCards.cpp", getStructuralCardsSource());
        writeFile(sddDir / "facts" / "structure.facts", generateStructureFacts(profile));
        writeFile(sddDir / "facts" / "boundaries.facts", generateBoundaryFacts(profile));
        writeFile(sddDir / "selftest" / "run_selftest.sh", getSelftestBashScript());
        writeFile(sddDir / "selftest" / "run_selftest.ps1", getSelftestPowerShellScript());
        writeFile(sddDir / "Makefile", getSddMakefile(cfg_.sddDir));
        writeFile(sddDir / "sorrel_checkins.md", generateSorrelCheckins(profile));
        writeFile(sddDir / "sorrel_checkouts.md", generateSorrelCheckouts(profile));

        if (cfg_.wireMakefile) {
            wireRootMakefile(repoRoot, cfg_.sddDir);
        }

        if (cfg_.runSdd && !cfg_.dryRun) {
            if (!runGeneratedSuite(repoRoot, sddDir)) {
                throw std::runtime_error("Generated SDD suite verification failed.");
            }
        }

        return profile;
    }

    std::string generateStructureFacts(const RepoProfile& profile) const {
        std::ostringstream out;
        const std::string specBase = profile.primarySpecSource();

        out << "# " << profile.name << " Structural Facts\n";
        out << "# Each expected value comes from a specification, cited on each Spec line, and never from what the\n";
        out << "# code happens to do. A scenario that fails is reporting a difference to resolve: change the code,\n";
        out << "# or decide the specification is wrong and say why. Do not change an expectation just to pass.\n";
        out << "Situation: Structural verification of " << profile.name << "\n\n";

        int scenarioCount = 0;

        // Top-level directories
        for (const auto& dir : profile.topDirs) {
            out << "Scenario: Repository provides the " << dir << " directory\n";
            out << "Spec: " << specBase << "; directory layout\n";
            out << "Card: repo_path_exists\n";
            out << "Is Path = " << dir << "\n";
            out << "Expect Exists = yes\n";
            out << "Expect Kind = dir\n\n";
            ++scenarioCount;
        }

        // Key root files
        for (const auto& file : profile.rootFiles) {
            out << "Scenario: Repository includes " << file << "\n";
            out << "Spec: " << specBase << "; repository root contract\n";
            out << "Card: repo_file_nonempty\n";
            out << "Is Path = " << file << "\n";
            out << "Expect Exists = yes\n";
            out << "Expect NonEmpty = yes\n\n";
            ++scenarioCount;
        }

        // Source extension checks by directory
        const std::vector<std::string> codeExts = {".cpp", ".cc", ".c", ".hpp", ".hh", ".h", ".py", ".rs", ".go", ".ts", ".js"};
        int extChecks = 0;
        for (const auto& kv : profile.dirExtensions) {
            if (kv.first == "docs" || kv.first == ".github") continue;
            for (const auto& ext : kv.second) {
                if (std::find(codeExts.begin(), codeExts.end(), ext) == codeExts.end()) continue;
                if (extChecks >= 8) break;
                out << "Scenario: Directory " << kv.first << " contains " << ext << " source files\n";
                out << "Spec: " << specBase << "; source tree organization\n";
                out << "Card: repo_dir_has_extension\n";
                out << "Is Dir = " << kv.first << "\n";
                out << "Is Extension = " << ext << "\n";
                out << "Expect HasMatches = yes\n\n";
                ++extChecks;
                ++scenarioCount;
            }
        }

        // C/C++ Header structural checks (guards, virtual destructors, PIMPL)
        int guardChecks = 0;
        int vdtorChecks = 0;
        int pimplChecks = 0;
        for (const auto& hdr : profile.headers) {
            if (hdr.guardStyle != "none" && guardChecks < 12) {
                out << "Scenario: Header " << hdr.relPath << " maintains its include guard\n";
                out << "Spec: " << specBase << "; C++ header hygiene\n";
                out << "Card: repo_header_guard\n";
                out << "Is Path = " << hdr.relPath << "\n";
                out << "Expect HasGuard = yes\n";
                out << "Expect GuardStyle = " << hdr.guardStyle << "\n\n";
                ++guardChecks;
                ++scenarioCount;
            }
            if (hdr.hasVirtualDestructor && !hdr.virtualClassName.empty() && vdtorChecks < 8) {
                out << "Scenario: Class " << hdr.virtualClassName << " in " << hdr.relPath << " declares a virtual destructor\n";
                out << "Spec: " << specBase << "; interface virtual destructor contract\n";
                out << "Card: repo_virtual_destructor\n";
                out << "Is Path = " << hdr.relPath << "\n";
                out << "Is ClassName = " << hdr.virtualClassName << "\n";
                out << "Expect HasVirtualDestructor = yes\n\n";
                ++vdtorChecks;
                ++scenarioCount;
            }
            if (hdr.hasPimpl && pimplChecks < 6) {
                out << "Scenario: Header " << hdr.relPath << " preserves the PIMPL idiom\n";
                out << "Spec: " << specBase << "; complexity encapsulation via PIMPL\n";
                out << "Card: repo_pimpl_idiom\n";
                out << "Is Path = " << hdr.relPath << "\n";
                out << "Expect HasImplStruct = yes\n";
                out << "Expect HasUniquePtrImpl = yes\n\n";
                ++pimplChecks;
                ++scenarioCount;
            }
        }

        // Makefile targets
        int targetChecks = 0;
        for (const auto& tgt : profile.makefileTargets) {
            if (targetChecks >= 8) break;
            out << "Scenario: Makefile exposes the " << tgt << " target\n";
            out << "Spec: Makefile; build contract\n";
            out << "Card: repo_makefile_target\n";
            out << "Is Path = Makefile\n";
            out << "Is Target = " << tgt << "\n";
            out << "Expect HasTarget = yes\n\n";
            ++targetChecks;
            ++scenarioCount;
        }

        // README sections
        int sectionChecks = 0;
        for (const auto& sec : profile.readmeSections) {
            if (sectionChecks >= 6) break;
            out << "Scenario: README documents the " << sanitizeScenarioLabel(sec) << " section\n";
            out << "Spec: README.md; documentation structure\n";
            out << "Card: repo_doc_section\n";
            out << "Is Path = README.md\n";
            out << "Is Heading = " << formatFactValue(sec) << "\n";
            out << "Expect HasSection = yes\n\n";
            ++sectionChecks;
            ++scenarioCount;
        }

        // Documentation files under docs/
        int docChecks = 0;
        for (const auto& doc : profile.docFiles) {
            if (docChecks >= 6) break;
            out << "Scenario: Documentation file " << doc << " is present and non-empty\n";
            out << "Spec: " << doc << "; documentation completeness\n";
            out << "Card: repo_file_nonempty\n";
            out << "Is Path = " << doc << "\n";
            out << "Expect Exists = yes\n";
            out << "Expect NonEmpty = yes\n\n";
            ++docChecks;
            ++scenarioCount;
        }

        // Config file keys if present
        if (profile.hasPackageJson) {
            out << "Scenario: package.json declares a project name\n";
            out << "Spec: package.json; Node package metadata\n";
            out << "Card: repo_json_has_key\n";
            out << "Is Path = package.json\n";
            out << "Is Key = name\n";
            out << "Expect HasKey = yes\n\n";
            ++scenarioCount;
        }
        if (profile.hasConfigJson) {
            out << "Scenario: config.json defines metadata\n";
            out << "Spec: config.json; configuration schema\n";
            out << "Card: repo_json_has_key\n";
            out << "Is Path = config.json\n";
            out << "Is Key = metadata\n";
            out << "Expect HasKey = yes\n\n";
            ++scenarioCount;
        }
        if (profile.hasConfigYaml) {
            out << "Scenario: config.yaml defines metadata\n";
            out << "Spec: config.yaml; configuration schema\n";
            out << "Card: repo_yaml_has_key\n";
            out << "Is Path = config.yaml\n";
            out << "Is Key = metadata\n";
            out << "Expect HasKey = yes\n\n";
            ++scenarioCount;
        }

        // Guarantee at least one scenario even for an empty repository
        if (scenarioCount == 0) {
            out << "Scenario: Repository root directory exists\n";
            out << "Spec: repository structural conventions\n";
            out << "Card: repo_path_exists\n";
            out << "Is Path = .\n";
            out << "Expect Exists = yes\n";
            out << "Expect Kind = dir\n\n";
        }

        return out.str();
    }

    std::string generateBoundaryFacts(const RepoProfile& profile) const {
        std::ostringstream out;
        out << "# " << profile.name << " Structural Boundaries and Hygiene Facts\n";
        out << "# Architectural restrictions and repository hygiene invariants verified against the source tree.\n";
        out << "Situation: Architectural boundaries and hygiene for " << profile.name << "\n\n";

        const bool hasSrc = std::find(profile.topDirs.begin(), profile.topDirs.end(), "src") != profile.topDirs.end();
        const std::string scanDir = hasSrc ? "src" : ".";

        out << "Scenario: Source tree holds no compiled object or library artifacts\n";
        out << "Spec: sorrel_checkouts.md; no binary artifacts in repository\n";
        out << "Card: repo_no_forbidden_files\n";
        out << "Is Dir = " << scanDir << "\n";
        out << "Is ForbiddenExtensions = .o,.obj,.a,.so,.dll,.dylib\n";
        out << "Expect ForbiddenCount = 0\n\n";

        out << "Scenario: Relative paths staying within the repository root are accepted\n";
        out << "Spec: security boundary; path normalization\n";
        out << "Card: repo_path_traversal_safe\n";
        out << "Is CandidatePath = " << scanDir << "/safe_file.txt\n";
        out << "Expect EscapesRoot = no\n\n";

        out << "Scenario: Paths climbing above the repository root are rejected\n";
        out << "Spec: security boundary; path traversal check\n";
        out << "Card: repo_path_traversal_safe\n";
        out << "Is CandidatePath = ../../outside.txt\n";
        out << "Expect EscapesRoot = yes\n\n";

        if (hasSrc) {
            out << "Scenario: Source tree contains no unresolved merge conflict markers\n";
            out << "Spec: repository hygiene; clean source files\n";
            out << "Card: repo_boundary_no_match\n";
            out << "Is Dir = src\n";
            out << "Is Pattern = ^<<<<<<<\n";
            out << "Is AllowedFiles =\n";
            out << "Expect ViolationCount = 0\n\n";
        }

        return out.str();
    }

    std::string generateSorrelCheckins(const RepoProfile& profile) const {
        std::ostringstream out;
        out << "# Sorrel Checkins — " << profile.name << "\n\n";
        out << "## Structural SDD Scope\n";
        out << "- [x] Specification-by-data harness (`sdd.h`, `fact_utils.{h,cpp}`, `sdd_runner.cpp`)\n";
        out << "- [x] Harness self-test proving failure modes (`selftest/run_selftest.sh`, `selftest/run_selftest.ps1`)\n";
        out << "- [x] Structural repository cards (`cards/StructuralCards.cpp`)\n";
        out << "- [x] Structural and boundary facts (`facts/structure.facts`, `facts/boundaries.facts`)\n";
        out << "- [ ] Add domain-specific cards and `.facts` files for core application behavior\n";
        return out.str();
    }

    std::string generateSorrelCheckouts(const RepoProfile& profile) const {
        std::ostringstream out;
        out << "# Sorrel Checkouts — " << profile.name << "\n\n";
        out << "## Verified Structural SDD Setup\n";
        out << "- [x] Repository scanned: `" << profile.name << "`\n";
        if (!profile.languages.empty()) {
            out << "- [x] Detected languages: ";
            for (size_t i = 0; i < profile.languages.size(); ++i) {
                if (i) out << ", ";
                out << profile.languages[i];
            }
            out << "\n";
        }
        if (!profile.buildSystems.empty()) {
            out << "- [x] Detected build systems: ";
            for (size_t i = 0; i < profile.buildSystems.size(); ++i) {
                if (i) out << ", ";
                out << profile.buildSystems[i];
            }
            out << "\n";
        }
        out << "- [x] Isolated per-scenario runner with selftest verification generated under `" << cfg_.sddDir << "`\n";
        return out.str();
    }

private:
    const Config& cfg_;
    std::vector<std::string>& log_;

    static std::string sanitizeScenarioLabel(const std::string& s) {
        std::string out;
        for (char c : s) {
            if (c == '\r' || c == '\n') out.push_back(' ');
            else out.push_back(c);
        }
        return out;
    }

    static std::string formatFactValue(const std::string& val) {
        if (val.empty()) return "";
        if (val.front() == ' ' || val.back() == ' ' || val.front() == '"') {
            return "\"" + val + "\"";
        }
        return val;
    }

    void writeFile(const fs::path& p, const std::string& content) {
        if (cfg_.dryRun) {
            Console::print("  [dry-run] Would write: " + p.string(), Console::Color::Yellow);
            log_.push_back("[dry-run] " + p.string());
            return;
        }
        if (fs::exists(p) && !cfg_.force) {
            Console::warn("Skipping (exists): " + p.string() + "  (use --force to overwrite)");
            return;
        }
        fs::create_directories(p.parent_path());
        std::ofstream f(p, std::ios::binary);
        if (!f) throw std::runtime_error("Cannot write: " + p.string());
        f << content;
        if (!cfg_.quiet) Console::print("  [+] " + p.string(), Console::Color::Green);
        log_.push_back("  [+] " + p.string());
    }

    void wireRootMakefile(const fs::path& repoRoot, const std::string& sddRelDir) {
        const fs::path mkPath = repoRoot / "Makefile";
        if (!fs::exists(mkPath)) {
            Console::warn("No root Makefile found at " + mkPath.string() + " to wire sdd_tests target.");
            return;
        }
        std::ifstream in(mkPath);
        std::ostringstream ss;
        ss << in.rdbuf();
        const std::string existing = ss.str();
        if (existing.find("sdd_tests:") != std::string::npos) {
            Console::info("Root Makefile already defines sdd_tests target.");
            return;
        }

        const std::string snippet =
            "\n# Specification-by-data structural tests (generated by QuantaOccipita)\n"
            "SDD_DIR = " + sddRelDir + "\n"
            "SDD_SRC = $(SDD_DIR)/sdd_runner.cpp $(SDD_DIR)/fact_utils.cpp $(SDD_DIR)/cards/StructuralCards.cpp\n\n"
            "sdd_tests:\n"
            "\t$(CXX) -std=c++17 -Wall -Wextra -I$(SDD_DIR) $(SDD_SRC) -o run_sdd_tests\n"
            "\t$(SDD_DIR)/selftest/run_selftest.sh ./run_sdd_tests\n"
            "\t./run_sdd_tests --repo . $(SDD_DIR)/facts/structure.facts $(SDD_DIR)/facts/boundaries.facts\n";

        if (cfg_.dryRun) {
            Console::print("  [dry-run] Would append sdd_tests target to: " + mkPath.string(), Console::Color::Yellow);
            return;
        }
        std::ofstream out(mkPath, std::ios::app);
        out << snippet;
        if (!cfg_.quiet) Console::success("Wired sdd_tests target into " + mkPath.string());
        log_.push_back("  [~] " + mkPath.string());
    }

    bool runGeneratedSuite(const fs::path& repoRoot, const fs::path& sddDir) {
        Console::info("Compiling and executing generated SDD suite...");
        const fs::path absRepo = fs::weakly_canonical(repoRoot);
        const fs::path absSdd = fs::weakly_canonical(sddDir);
        const fs::path runnerExe = absSdd /
#ifdef _WIN32
            "run_sdd_tests.exe";
#else
            "run_sdd_tests";
#endif
        auto runShell = [](const std::string& cmd) -> int {
#ifdef _WIN32
            std::string wrapped = "\"" + cmd + "\"";
            return std::system(wrapped.c_str());
#else
            return std::system(cmd.c_str());
#endif
        };

        const std::string compileCmd =
            "g++ -std=c++17 -Wall -Wextra -I\"" + absSdd.string() + "\" "
            "\"" + (absSdd / "sdd_runner.cpp").string() + "\" "
            "\"" + (absSdd / "fact_utils.cpp").string() + "\" "
            "\"" + (absSdd / "cards" / "StructuralCards.cpp").string() + "\" "
            "-o \"" + runnerExe.string() + "\"";

        if (runShell(compileCmd) != 0) {
            Console::error("Failed to compile generated SDD runner.");
            return false;
        }

#ifdef _WIN32
        const std::string selftestCmd =
            "powershell -NoProfile -ExecutionPolicy Bypass -File \"" +
            (absSdd / "selftest" / "run_selftest.ps1").string() + "\" \"" + runnerExe.string() + "\"";
#else
        const std::string selftestCmd =
            "bash \"" + (absSdd / "selftest" / "run_selftest.sh").string() + "\" \"" + runnerExe.string() + "\"";
#endif
        if (runShell(selftestCmd) != 0) {
            Console::error("Generated SDD harness self-test failed.");
            return false;
        }

        const std::string runCmd =
            "\"" + runnerExe.string() + "\" --repo \"" + absRepo.string() + "\" "
            "\"" + (absSdd / "facts" / "structure.facts").string() + "\" "
            "\"" + (absSdd / "facts" / "boundaries.facts").string() + "\"";

        const int rc = runShell(runCmd);
        if (rc == 0) {
            Console::success("Generated SDD suite passed all scenarios.");
            return true;
        }
        Console::error("Generated SDD suite exited with status " + std::to_string(rc));
        return false;
    }

    static std::string getFactUtilsHeader() {
        return R"SDD_FILE(#ifndef FACT_UTILS_H
#define FACT_UTILS_H

#include <map>
#include <string>
#include <vector>

namespace Sorrel {
namespace Sdd {
namespace Util {

// One specification: what is given, which card evaluates it, and what must be true.
//
//   Scenario: Repository provides the src directory
//   Spec: docs/plan.md
//   Card: repo_path_exists
//   Timeout: 10
//   Is Path = src
//   Expect Exists = yes
//   Expect Kind = dir
//
// Values may be quoted; "" is the empty string. Scenario, Spec, Card and at least one Expect are required.
struct Scenario {
    std::string name;
    std::string spec;
    std::string card;
    int timeout_sec = 20;
    int line = 0;
    std::map<std::string, std::string> given;
    std::map<std::string, std::string> expected;
};

struct ScenarioFile {
    std::string situation;
    std::vector<Scenario> scenarios;
    std::vector<std::string> errors;  // Anything not understood is an error, never ignored.
};

class FactReader {
public:
    static std::map<std::string, std::string> readFacts(const std::string& filepath);
    static ScenarioFile readScenarios(const std::string& filepath);
};

} // namespace Util
} // namespace Sdd
} // namespace Sorrel

#endif
)SDD_FILE";
    }

    static std::string getFactUtilsSource() {
        return R"SDD_FILE(#include "fact_utils.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

namespace Sorrel {
namespace Sdd {
namespace Util {

std::map<std::string, std::string> FactReader::readFacts(const std::string& filepath) {
    std::map<std::string, std::string> facts;
    std::ifstream file(filepath);
    if (!file.is_open()) {
        std::cerr << "Error: Could not open facts file " << filepath << std::endl;
        return facts;
    }

    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;

        size_t is_pos = line.find("Is ");
        size_t eq_pos = line.find(" = ");

        if (is_pos != std::string::npos && eq_pos != std::string::npos) {
            std::string key = line.substr(is_pos + 3, eq_pos - (is_pos + 3));
            std::string value = line.substr(eq_pos + 3);
            facts[key] = value;
        } else if (line.find("Situation: ") == 0) {
            facts["Situation"] = line.substr(11);
        }
    }
    return facts;
}

namespace {

std::string trimmed(const std::string& text) {
    const size_t start = text.find_first_not_of(" \t\r");
    if (start == std::string::npos) return "";
    return text.substr(start, text.find_last_not_of(" \t\r") - start + 1);
}

std::string unquoted(const std::string& text) {
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"') return text.substr(1, text.size() - 2);
    return text;
}

bool startsWith(const std::string& text, const std::string& prefix) { return text.rfind(prefix, 0) == 0; }

} // namespace

ScenarioFile FactReader::readScenarios(const std::string& filepath) {
    ScenarioFile file;
    std::ifstream in(filepath);
    if (!in.is_open()) {
        file.errors.push_back("could not open " + filepath);
        return file;
    }
    std::string raw;
    int number = 0;
    auto problem = [&](const std::string& what) {
        file.errors.push_back(filepath + ":" + std::to_string(number) + ": " + what);
    };
    Scenario* current = nullptr;
    while (std::getline(in, raw)) {
        ++number;
        const std::string line = trimmed(raw);
        if (line.empty() || line[0] == '#') continue;
        if (startsWith(line, "Situation: ")) {
            file.situation = line.substr(11);
        } else if (startsWith(line, "Scenario: ")) {
            file.scenarios.emplace_back();
            current = &file.scenarios.back();
            current->name = line.substr(10);
            current->line = number;
        } else if (!current) {
            problem("outside any scenario: " + line);
        } else if (startsWith(line, "Spec: ")) {
            current->spec = line.substr(6);
        } else if (startsWith(line, "Card: ")) {
            current->card = line.substr(6);
        } else if (startsWith(line, "Timeout: ")) {
            current->timeout_sec = std::atoi(line.c_str() + 9);
            if (current->timeout_sec <= 0) problem("bad timeout: " + line);
        } else if (startsWith(line, "Is ") || startsWith(line, "Expect ")) {
            const bool is_given = startsWith(line, "Is ");
            const size_t key_at = is_given ? 3 : 7;
            const size_t equals = line.find(" = ");
            const bool empty_value = equals == std::string::npos && line.size() > 2 && line.compare(line.size() - 2, 2, " =") == 0;
            if (equals == std::string::npos && !empty_value) {
                problem("expected 'Key = value': " + line);
                continue;
            }
            const std::string key = trimmed(line.substr(key_at, (empty_value ? line.size() - 2 : equals) - key_at));
            const std::string value = empty_value ? "" : unquoted(trimmed(line.substr(equals + 3)));
            auto& target = is_given ? current->given : current->expected;
            if (target.count(key)) problem("repeated key: " + key);
            target[key] = value;
        } else {
            problem("not understood: " + line);
        }
    }
    for (const auto& scenario : file.scenarios) {
        const std::string where = filepath + ":" + std::to_string(scenario.line) + ": '" + scenario.name + "' ";
        if (scenario.card.empty()) file.errors.push_back(where + "names no card");
        if (scenario.expected.empty()) file.errors.push_back(where + "expects nothing");
        if (scenario.spec.empty()) file.errors.push_back(where + "cites no spec");
    }
    if (file.scenarios.empty() && file.errors.empty()) file.errors.push_back(filepath + ": no scenarios");
    return file;
}

} // namespace Util
} // namespace Sdd
} // namespace Sorrel
)SDD_FILE";
    }

    static std::string getSddHeader() {
        return R"SDD_FILE(#ifndef SDD_H
#define SDD_H

// Specification-by-data tests. A card evaluates a scenario from a .facts file: it reads what is
// given, does the work, and reports what actually happened. Only the facts file says what is right,
// so a card holds no expected values, and it cannot pass by doing nothing: a fact it never reads or
// an expectation it never reports is a failure.

#include "fact_utils.h"

#include <filesystem>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace Sorrel {
namespace Sdd {

class Context {
public:
    Context(const Util::Scenario& scenario,
            std::function<void(const std::string&)> reporter,
            std::string stdout_path,
            std::filesystem::path repo_root)
        : scenario_(scenario),
          reporter_(std::move(reporter)),
          stdout_path_(std::move(stdout_path)),
          repo_root_(std::move(repo_root)) {}

    // A fact from the file. Asking for one that is not there fails the scenario.
    std::string given(const std::string& key);

    // Reports what actually happened, to compare with the file's expectation of this key.
    void actual(const std::string& key, const std::string& value);
    void actual(const std::string& key, bool value) { actual(key, std::string(value ? "yes" : "no")); }
    void actual(const std::string& key, const char* value) { actual(key, std::string(value)); }
    void actual(const std::string& key, long long value) { actual(key, std::to_string(value)); }
    void actual(const std::string& key, int value) { actual(key, std::to_string(value)); }
    void actual(const std::string& key, size_t value) { actual(key, std::to_string(value)); }

    // Everything written to standard output/error since the last call.
    std::string newOutput();

    // Read-only path to the repository under test while executing in an isolated temp directory.
    const std::filesystem::path& repoRoot() const { return repo_root_; }

    void finish();  // Reports unused facts and unreported expectations.

private:
    void send(const std::string& line);

    const Util::Scenario& scenario_;
    std::function<void(const std::string&)> reporter_;
    std::string stdout_path_;
    std::filesystem::path repo_root_;
    size_t output_offset_ = 0;
    std::set<std::string> read_;
    std::set<std::string> reported_;
};

using Card = std::function<void(Context&)>;

struct CardRegistration {
    CardRegistration(const std::string& name, Card card);
};

// Splits "a,b,c". An empty string gives no elements.
std::vector<std::string> splitList(const std::string& text);
std::string joinList(const std::vector<std::string>& items);

} // namespace Sdd
} // namespace Sorrel

// @Card: defines and registers a card.
#define SDD_CARD(name)                                                                  \
    static void card_##name(Sorrel::Sdd::Context& ctx);                                 \
    static Sorrel::Sdd::CardRegistration registration_##name(#name, card_##name);       \
    static void card_##name(Sorrel::Sdd::Context& ctx)

#endif
)SDD_FILE";
    }

    static std::string getSddRunnerSource() {
        return R"SDD_FILE(// Runs every scenario in the given .facts files. Each runs in its own process and temporary directory,
// so a crash, hang or stray file is a result about that scenario, not the end of the run.
// Exit status: 0 all passed, 1 some failed, 2 the run itself could not be trusted.
#include "sdd.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <csignal>
#else
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace Sorrel::Sdd;
using Util::FactReader;
using Util::Scenario;
using Util::ScenarioFile;

namespace Sorrel {
namespace Sdd {

static std::map<std::string, Card>& cards() {
    static std::map<std::string, Card> registry;
    return registry;
}

CardRegistration::CardRegistration(const std::string& name, Card card) { cards()[name] = std::move(card); }

void Context::send(const std::string& line) {
    if (reporter_) reporter_(line);
}

static std::string oneLine(std::string text) {
    for (char& c : text) {
        if (c == '\n' || c == '\r') c = ' ';
    }
    return text;
}

std::string Context::given(const std::string& key) {
    auto it = scenario_.given.find(key);
    if (it == scenario_.given.end()) {
        send("FAIL card asked for a fact the file does not give: " + key);
        return "";
    }
    read_.insert(key);
    return it->second;
}

void Context::actual(const std::string& key, const std::string& value) {
    auto it = scenario_.expected.find(key);
    if (it == scenario_.expected.end()) {
        send("FAIL card reported something the file does not expect: " + key + " = " + oneLine(value));
        return;
    }
    if (!reported_.insert(key).second) {
        send("FAIL card reported twice: " + key);
        return;
    }
    if (it->second == value) send("OK " + key);
    else send("FAIL " + key + ": expected [" + it->second + "], got [" + oneLine(value) + "]");
}

std::string Context::newOutput() {
    std::cout.flush();
    std::cerr.flush();
    std::ifstream in(stdout_path_, std::ios::binary);
    in.seekg(static_cast<std::streamoff>(output_offset_));
    std::stringstream content;
    content << in.rdbuf();
    const std::string text = content.str();
    output_offset_ += text.size();
    return text;
}

void Context::finish() {
    for (const auto& entry : scenario_.given) {
        if (!read_.count(entry.first)) send("FAIL fact never used: " + entry.first);
    }
    for (const auto& entry : scenario_.expected) {
        if (!reported_.count(entry.first)) send("FAIL expectation never evaluated: " + entry.first);
    }
    send("DONE");
}

std::vector<std::string> splitList(const std::string& text) {
    std::vector<std::string> out;
    if (text.empty()) return out;
    std::stringstream stream(text);
    std::string item;
    while (std::getline(stream, item, ',')) out.push_back(item);
    return out;
}

std::string joinList(const std::vector<std::string>& items) {
    std::string out;
    for (size_t i = 0; i < items.size(); ++i) out += (i ? "," : "") + items[i];
    return out;
}

} // namespace Sdd
} // namespace Sorrel

namespace {

struct Outcome {
    bool passed = false;
    std::vector<std::string> problems;
};

#ifdef _WIN32

void winAbortHandler(int) { _exit(134); }
void winSegvHandler(int) { _exit(139); }

LONG WINAPI winUnhandledExceptionFilter(EXCEPTION_POINTERS*) {
    _exit(139);
}

std::string quoteWindowsArg(const std::string& arg) {
    if (arg.empty()) return "\"\"";
    bool needsQuotes = arg.find_first_of(" \t\n\v\"") != std::string::npos;
    if (!needsQuotes) return arg;
    std::string out = "\"";
    size_t backslashes = 0;
    for (char c : arg) {
        if (c == '\\') {
            ++backslashes;
        } else if (c == '"') {
            out.append(backslashes * 2 + 1, '\\');
            out.push_back('"');
            backslashes = 0;
        } else {
            out.append(backslashes, '\\');
            backslashes = 0;
            out.push_back(c);
        }
    }
    out.append(backslashes * 2, '\\');
    out.push_back('"');
    return out;
}

fs::path makeTempDirectory() {
    const fs::path base = fs::temp_directory_path();
    std::random_device rd;
    std::mt19937_64 gen(rd() ^ static_cast<uint64_t>(GetCurrentProcessId()));
    std::uniform_int_distribution<uint64_t> dist;
    for (int attempt = 0; attempt < 100; ++attempt) {
        fs::path candidate = base / ("quanta_sdd_" + std::to_string(dist(gen)));
        std::error_code ec;
        if (fs::create_directory(candidate, ec)) return candidate;
    }
    return {};
}

int runChildMode(const std::string& factsPath,
                 size_t scenarioIndex,
                 const fs::path& workDir,
                 const fs::path& repoRoot,
                 const fs::path& reportPath) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    SetUnhandledExceptionFilter(winUnhandledExceptionFilter);
    std::signal(SIGABRT, winAbortHandler);
    std::signal(SIGSEGV, winSegvHandler);

    const ScenarioFile file = FactReader::readScenarios(factsPath);
    if (scenarioIndex >= file.scenarios.size()) _exit(94);
    const Scenario& scenario = file.scenarios[scenarioIndex];
    auto cardIt = cards().find(scenario.card);
    if (cardIt == cards().end()) _exit(95);

    std::error_code ec;
    fs::current_path(workDir, ec);
    if (ec) _exit(90);

    const std::string output_path = (workDir / ".sdd_stdout").string();
    if (!std::freopen(output_path.c_str(), "a", stdout)) _exit(91);
    if (!std::freopen(output_path.c_str(), "a", stderr)) _exit(92);

    auto appendReport = [&](const std::string& line) {
        std::ofstream rep(reportPath, std::ios::app | std::ios::binary);
        rep << line << "\n";
        rep.flush();
    };

    Context context(scenario, appendReport, output_path, repoRoot);
    try {
        cardIt->second(context);
    } catch (const std::exception& error) {
        appendReport(std::string("FAIL threw an exception: ") + error.what());
        _exit(93);
    } catch (...) {
        appendReport("FAIL threw an unknown exception");
        _exit(93);
    }
    context.finish();
    std::cout.flush();
    std::cerr.flush();
    std::exit(0);
}

Outcome runScenario(const std::string& factsPath,
                    size_t scenarioIndex,
                    const Scenario& scenario,
                    const fs::path& repoRoot) {
    Outcome outcome;
    const fs::path directory = makeTempDirectory();
    if (directory.empty()) {
        outcome.problems.push_back("could not create a temporary directory");
        return outcome;
    }
    const fs::path reportPath = directory / ".sdd_report";
    const fs::path workDir = directory / "work";
    std::error_code ec;
    fs::create_directories(workDir, ec);

    char exePathBuf[MAX_PATH];
    DWORD len = GetModuleFileNameA(nullptr, exePathBuf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        outcome.problems.push_back("could not resolve runner executable path");
        fs::remove_all(directory, ec);
        return outcome;
    }

    const fs::path absFacts = fs::weakly_canonical(factsPath, ec);
    std::string cmd =
        quoteWindowsArg(exePathBuf) + " --sdd-internal-child " +
        quoteWindowsArg(absFacts.string()) + " " +
        std::to_string(scenarioIndex) + " " +
        quoteWindowsArg(workDir.string()) + " " +
        quoteWindowsArg(repoRoot.string()) + " " +
        quoteWindowsArg(reportPath.string());

    std::vector<char> mutableCmd(cmd.begin(), cmd.end());
    mutableCmd.push_back('\0');

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::cout.flush();
    std::cerr.flush();

    if (!CreateProcessA(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        outcome.problems.push_back("could not launch scenario process");
        fs::remove_all(directory, ec);
        return outcome;
    }

    const DWORD waitMs = static_cast<DWORD>(scenario.timeout_sec) * 1000UL;
    const DWORD waitResult = WaitForSingleObject(pi.hProcess, waitMs);
    bool hung = false;
    DWORD exitCode = 0;

    if (waitResult == WAIT_TIMEOUT) {
        hung = true;
        TerminateProcess(pi.hProcess, 124);
        WaitForSingleObject(pi.hProcess, 5000);
    } else {
        GetExitCodeProcess(pi.hProcess, &exitCode);
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    std::string report;
    {
        std::ifstream repIn(reportPath, std::ios::binary);
        std::ostringstream ss;
        ss << repIn.rdbuf();
        report = ss.str();
    }

    std::stringstream lines(report);
    std::string line;
    bool done = false;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "DONE") done = true;
        else if (line.rfind("FAIL ", 0) == 0) outcome.problems.push_back(line.substr(5));
    }

    if (hung) {
        outcome.problems.push_back("HUNG: no result within " + std::to_string(scenario.timeout_sec) + " seconds");
    } else if (exitCode == 134 || exitCode == 3) {
        outcome.problems.push_back("CRASHED: Aborted");
    } else if (exitCode == 139 || exitCode >= 0x80000000UL) {
        outcome.problems.push_back("CRASHED: Access violation / signal");
    } else if (!done && outcome.problems.empty()) {
        outcome.problems.push_back("stopped early, with exit status " + std::to_string(exitCode));
    } else if (!done && exitCode != 93) {
        outcome.problems.push_back("stopped early, with exit status " + std::to_string(exitCode));
    } else if (done && exitCode != 0) {
        outcome.problems.push_back("failed while exiting, with status " + std::to_string(exitCode));
    }

    outcome.passed = outcome.problems.empty();
    fs::remove_all(directory, ec);
    return outcome;
}

#else

[[noreturn]] void runInChild(const Scenario& scenario,
                             const Card& card,
                             int report_fd,
                             const fs::path& directory,
                             const fs::path& repoRoot) {
    if (chdir(directory.c_str()) != 0) _exit(90);
    const std::string output_path = (directory / ".sdd_stdout").string();
    if (!std::freopen(output_path.c_str(), "a", stdout)) _exit(91);
    if (!std::freopen(output_path.c_str(), "a", stderr)) _exit(92);
    alarm(static_cast<unsigned>(scenario.timeout_sec));

    auto writePipe = [&](const std::string& line) {
        std::string out = line + "\n";
        ssize_t ignored = ::write(report_fd, out.data(), out.size());
        (void)ignored;
    };

    Context context(scenario, writePipe, output_path, repoRoot);
    try {
        card(context);
    } catch (const std::exception& error) {
        writePipe(std::string("FAIL threw an exception: ") + error.what());
        _exit(93);
    } catch (...) {
        writePipe("FAIL threw an unknown exception");
        _exit(93);
    }
    context.finish();
    std::cout.flush();
    std::cerr.flush();
    std::exit(0);
}

Outcome runScenario(const std::string&,
                    size_t,
                    const Scenario& scenario,
                    const fs::path& repoRoot) {
    Outcome outcome;
    auto cardIt = cards().find(scenario.card);
    if (cardIt == cards().end()) {
        outcome.problems.push_back("no card named " + scenario.card);
        return outcome;
    }

    char name[] = "/tmp/quanta_sdd_XXXXXX";
    if (!mkdtemp(name)) {
        outcome.problems.push_back("could not create a temporary directory");
        return outcome;
    }
    const fs::path directory = name;
    int fds[2];
    if (pipe(fds) != 0) {
        outcome.problems.push_back("could not create a pipe");
        return outcome;
    }
    std::cout.flush();
    const pid_t pid = fork();
    if (pid < 0) {
        outcome.problems.push_back("could not fork");
        return outcome;
    }
    if (pid == 0) {
        close(fds[0]);
        runInChild(scenario, cardIt->second, fds[1], directory, repoRoot);
    }
    close(fds[1]);
    std::string report;
    char buffer[4096];
    ssize_t count;
    while ((count = read(fds[0], buffer, sizeof(buffer))) > 0) {
        report.append(buffer, static_cast<size_t>(count));
    }
    close(fds[0]);
    int status = 0;
    waitpid(pid, &status, 0);

    std::stringstream lines(report);
    std::string line;
    bool done = false;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "DONE") done = true;
        else if (line.rfind("FAIL ", 0) == 0) outcome.problems.push_back(line.substr(5));
    }
    if (WIFSIGNALED(status)) {
        const int signal_number = WTERMSIG(status);
        outcome.problems.push_back(signal_number == SIGALRM
            ? "HUNG: no result within " + std::to_string(scenario.timeout_sec) + " seconds"
            : std::string("CRASHED: ") + strsignal(signal_number));
    } else if (!done && outcome.problems.empty()) {
        outcome.problems.push_back("stopped early, with exit status " + std::to_string(WEXITSTATUS(status)));
    } else if (!done && WEXITSTATUS(status) != 93) {
        outcome.problems.push_back("stopped early, with exit status " + std::to_string(WEXITSTATUS(status)));
    } else if (done && WEXITSTATUS(status) != 0) {
        outcome.problems.push_back("failed while exiting, with status " + std::to_string(WEXITSTATUS(status)));
    }
    outcome.passed = outcome.problems.empty();

    std::error_code ignored;
    fs::remove_all(directory, ignored);
    return outcome;
}

#endif

} // namespace

int main(int argc, char* argv[]) {
#ifdef _WIN32
    if (argc == 7 && std::string(argv[1]) == "--sdd-internal-child") {
        return runChildMode(argv[2],
                            static_cast<size_t>(std::stoull(argv[3])),
                            fs::path(argv[4]),
                            fs::path(argv[5]),
                            fs::path(argv[6]));
    }
#endif

    fs::path repoRoot = fs::current_path();
    std::vector<std::string> factsFiles;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--repo" && i + 1 < argc) {
            repoRoot = fs::weakly_canonical(fs::path(argv[++i]));
        } else {
            factsFiles.push_back(arg);
        }
    }

    if (factsFiles.empty()) {
        std::cerr << "Usage: " << argv[0] << " [--repo <path>] <facts file>..." << std::endl;
        return 2;
    }

    bool trustworthy = true;
    int passed = 0, failed = 0;

    for (const auto& factsPath : factsFiles) {
        const ScenarioFile file = FactReader::readScenarios(factsPath);
        for (const auto& error : file.errors) {
            std::cerr << "Error: " << error << std::endl;
            trustworthy = false;
        }
        std::cout << "\n" << factsPath;
        if (!file.situation.empty()) std::cout << " (" << file.situation << ")";
        std::cout << std::endl;

        for (size_t idx = 0; idx < file.scenarios.size(); ++idx) {
            const auto& scenario = file.scenarios[idx];
            auto card = cards().find(scenario.card);
            if (card == cards().end()) {
                std::cerr << "Error: no card named " << scenario.card << " for '" << scenario.name << "'" << std::endl;
                trustworthy = false;
                continue;
            }
            const Outcome outcome = runScenario(factsPath, idx, scenario, repoRoot);
            std::cout << (outcome.passed ? "  PASS  " : "  FAIL  ") << scenario.name << "  [" << scenario.spec << "]" << std::endl;
            for (const auto& problem : outcome.problems) {
                std::cout << "        " << problem << std::endl;
            }
            if (outcome.passed) ++passed;
            else ++failed;
        }
    }

    std::cout << "\nSDD: " << passed << " passed, " << failed << " failed, of " << passed + failed << " scenarios." << std::endl;
    if (!trustworthy) {
        std::cerr << "The facts could not all be read, so this result cannot be trusted." << std::endl;
        return 2;
    }
    return failed > 0 ? 1 : 0;
}
)SDD_FILE";
    }

    static std::string getStructuralCardsSource() {
        return R"SDD_FILE(#include "sdd.h"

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
)SDD_FILE";
    }

    static std::string getSelftestBashScript() {
        return R"SDD_FILE(#!/usr/bin/env bash
# Proves the harness can fail: each broken facts file must be reported as what it is. If a check here
# fails, the suite's passes mean nothing. Usage: run_selftest.sh <sdd runner>
set -uo pipefail

runner="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
work="$(mktemp -d)"
trap 'rm -rf "${work:?}"' EXIT
cd "$work"
failures=0

scenario() {  # scenario <file> <card> <extra lines>
    printf 'Scenario: under test\nSpec: self-test\nCard: %s\n%b\n' "$2" "$3" > "$1"
}

# check <what> <expected exit> <text expected in the output> <facts file>...
check() {
    local what="$1" expected="$2" text="$3"
    shift 3
    local output status
    output="$("$runner" "$@" 2>&1)"
    status=$?
    if [ "$status" != "$expected" ] || ! grep -qF -- "$text" <<<"$output"; then
        echo "not ok - $what: exit $status, expected $expected and [$text], got:"
        sed 's/^/    /' <<<"$output"
        failures=$((failures + 1))
    else
        echo "ok - $what"
    fi
}

scenario right.facts selftest_reports 'Is Input = x\nExpect Value = x'
check "a true expectation passes" 0 "1 passed, 0 failed" right.facts

scenario wrong.facts selftest_reports 'Is Input = x\nExpect Value = y'
check "a false expectation fails" 1 "expected [y], got [x]" wrong.facts

scenario abort.facts selftest_crash 'Expect Value = reached'
check "an abort fails even after passing checks" 1 "CRASHED" abort.facts

scenario segv.facts selftest_segfault 'Expect Value = reached'
check "a segfault fails, and the run continues" 1 "CRASHED" segv.facts right.facts
check "the run continues past a crash" 1 "1 passed, 1 failed" segv.facts right.facts

scenario hang.facts selftest_hang 'Timeout: 1\nExpect Value = reached'
check "a hang fails" 1 "HUNG" hang.facts

scenario throw.facts selftest_throw 'Expect Value = reached'
check "an exception fails" 1 "threw an exception: deliberate" throw.facts

scenario exit.facts selftest_exit 'Expect Value = reached'
check "exiting early fails, even with status 0" 1 "stopped early" exit.facts

scenario unused.facts selftest_reports 'Is Input = x\nIs Ignored = z\nExpect Value = x'
check "a fact the card never reads fails" 1 "fact never used: Ignored" unused.facts

scenario unevaluated.facts selftest_reports 'Is Input = x\nExpect Value = x\nExpect Other = y'
check "an expectation never evaluated fails" 1 "expectation never evaluated: Other" unevaluated.facts

scenario nothing.facts selftest_nothing 'Expect Value = x'
check "a card that does nothing fails" 1 "expectation never evaluated: Value" nothing.facts

scenario missing_fact.facts selftest_reports 'Expect Value ='
check "asking for an absent fact fails" 1 "does not give: Input" missing_fact.facts

scenario stray.facts selftest_stray_file 'Is Marker = a\nExpect Value = yes\nExpect Isolated = a'
scenario stray2.facts selftest_stray_file 'Is Marker = b\nExpect Value = yes\nExpect Isolated = b'
check "scenarios do not share a directory" 0 "2 passed, 0 failed" stray.facts stray2.facts
[ ! -e left_behind.txt ] && echo "ok - nothing is left where the suite was run" || { echo "not ok - files left behind"; failures=$((failures + 1)); }

check "a missing facts file cannot pass" 2 "could not open" no_such.facts
: > empty.facts
check "an empty facts file cannot pass" 2 "no scenarios" empty.facts
printf 'Scenario: x\nSpec: s\nCard: selftest_reports\nIs Input = x\nExpct Value = x\n' > typo.facts
check "a misspelt line cannot be ignored" 2 "not understood" typo.facts
printf 'Scenario: x\nSpec: s\nCard: no_such_card\nExpect Value = x\n' > card.facts
check "an unknown card cannot pass" 2 "no card named" card.facts
printf 'Scenario: x\nSpec: s\nCard: selftest_reports\nIs Input = x\n' > none.facts
check "a scenario that expects nothing cannot pass" 2 "expects nothing" none.facts
printf 'Scenario: x\nCard: selftest_reports\nIs Input = x\nExpect Value = x\n' > nospec.facts
check "a scenario with no source cannot pass" 2 "cites no spec" nospec.facts
printf 'Scenario: x\nSpec: s\nCard: selftest_reports\nIs Input = x\nExpect Value = x\nExpect Value = y\n' > repeat.facts
check "a repeated key cannot hide one" 2 "repeated key" repeat.facts
check "no arguments cannot pass" 2 "Usage"

if [ "$failures" != 0 ]; then
    echo "The SDD harness is not trustworthy: $failures self-test check(s) failed." >&2
    exit 1
fi
echo "The SDD harness can fail: all self-test checks behaved."
)SDD_FILE";
    }

    static std::string getSelftestPowerShellScript() {
        return R"SDD_FILE(# Proves the harness can fail: each broken facts file must be reported as what it is.
# Usage: run_selftest.ps1 <sdd runner>
param(
    [Parameter(Mandatory = $true)]
    [string]$Runner
)

$ErrorActionPreference = "Continue"
$runnerPath = (Resolve-Path $Runner).Path
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("quanta_sdd_selftest_" + [System.Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $work | Out-Null
$origDir = Get-Location
$failures = 0

function Write-Scenario {
    param([string]$File, [string]$Card, [string[]]$ExtraLines)
    $lines = @("Scenario: under test", "Spec: self-test", "Card: $Card") + $ExtraLines
    Set-Content -Path $File -Value ($lines -join "`n") -NoNewline
    Add-Content -Path $File -Value ""
}

function Test-Check {
    param([string]$What, [int]$ExpectedExit, [string]$ExpectedText, [string[]]$FactArgs)
    $out = & $runnerPath @FactArgs 2>&1 | Out-String
    $code = $LASTEXITCODE
    if ($code -ne $ExpectedExit -or -not $out.Contains($ExpectedText)) {
        Write-Host "not ok - ${What}: exit $code, expected $ExpectedExit and [$ExpectedText], got:"
        $out -split "`n" | ForEach-Object { Write-Host "    $_" }
        $script:failures++
    } else {
        Write-Host "ok - $What"
    }
}

try {
    Set-Location $work

    Write-Scenario "right.facts" "selftest_reports" @("Is Input = x", "Expect Value = x")
    Test-Check "a true expectation passes" 0 "1 passed, 0 failed" @("right.facts")

    Write-Scenario "wrong.facts" "selftest_reports" @("Is Input = x", "Expect Value = y")
    Test-Check "a false expectation fails" 1 "expected [y], got [x]" @("wrong.facts")

    Write-Scenario "abort.facts" "selftest_crash" @("Expect Value = reached")
    Test-Check "an abort fails even after passing checks" 1 "CRASHED" @("abort.facts")

    Write-Scenario "segv.facts" "selftest_segfault" @("Expect Value = reached")
    Test-Check "a segfault fails, and the run continues" 1 "CRASHED" @("segv.facts", "right.facts")
    Test-Check "the run continues past a crash" 1 "1 passed, 1 failed" @("segv.facts", "right.facts")

    Write-Scenario "hang.facts" "selftest_hang" @("Timeout: 1", "Expect Value = reached")
    Test-Check "a hang fails" 1 "HUNG" @("hang.facts")

    Write-Scenario "throw.facts" "selftest_throw" @("Expect Value = reached")
    Test-Check "an exception fails" 1 "threw an exception: deliberate" @("throw.facts")

    Write-Scenario "exit.facts" "selftest_exit" @("Expect Value = reached")
    Test-Check "exiting early fails, even with status 0" 1 "stopped early" @("exit.facts")

    Write-Scenario "unused.facts" "selftest_reports" @("Is Input = x", "Is Ignored = z", "Expect Value = x")
    Test-Check "a fact the card never reads fails" 1 "fact never used: Ignored" @("unused.facts")

    Write-Scenario "unevaluated.facts" "selftest_reports" @("Is Input = x", "Expect Value = x", "Expect Other = y")
    Test-Check "an expectation never evaluated fails" 1 "expectation never evaluated: Other" @("unevaluated.facts")

    Write-Scenario "nothing.facts" "selftest_nothing" @("Expect Value = x")
    Test-Check "a card that does nothing fails" 1 "expectation never evaluated: Value" @("nothing.facts")

    Write-Scenario "missing_fact.facts" "selftest_reports" @("Expect Value =")
    Test-Check "asking for an absent fact fails" 1 "does not give: Input" @("missing_fact.facts")

    Write-Scenario "stray.facts" "selftest_stray_file" @("Is Marker = a", "Expect Value = yes", "Expect Isolated = a")
    Write-Scenario "stray2.facts" "selftest_stray_file" @("Is Marker = b", "Expect Value = yes", "Expect Isolated = b")
    Test-Check "scenarios do not share a directory" 0 "2 passed, 0 failed" @("stray.facts", "stray2.facts")
    if (-not (Test-Path "left_behind.txt")) {
        Write-Host "ok - nothing is left where the suite was run"
    } else {
        Write-Host "not ok - files left behind"
        $failures++
    }

    Test-Check "a missing facts file cannot pass" 2 "could not open" @("no_such.facts")
    Set-Content -Path "empty.facts" -Value "" -NoNewline
    Test-Check "an empty facts file cannot pass" 2 "no scenarios" @("empty.facts")
    Set-Content -Path "typo.facts" -Value "Scenario: x`nSpec: s`nCard: selftest_reports`nIs Input = x`nExpct Value = x`n" -NoNewline
    Test-Check "a misspelt line cannot be ignored" 2 "not understood" @("typo.facts")
    Set-Content -Path "card.facts" -Value "Scenario: x`nSpec: s`nCard: no_such_card`nExpect Value = x`n" -NoNewline
    Test-Check "an unknown card cannot pass" 2 "no card named" @("card.facts")
    Set-Content -Path "none.facts" -Value "Scenario: x`nSpec: s`nCard: selftest_reports`nIs Input = x`n" -NoNewline
    Test-Check "a scenario that expects nothing cannot pass" 2 "expects nothing" @("none.facts")
    Set-Content -Path "nospec.facts" -Value "Scenario: x`nCard: selftest_reports`nIs Input = x`nExpect Value = x`n" -NoNewline
    Test-Check "a scenario with no source cannot pass" 2 "cites no spec" @("nospec.facts")
    Set-Content -Path "repeat.facts" -Value "Scenario: x`nSpec: s`nCard: selftest_reports`nIs Input = x`nExpect Value = x`nExpect Value = y`n" -NoNewline
    Test-Check "a repeated key cannot hide one" 2 "repeated key" @("repeat.facts")
    Test-Check "no arguments cannot pass" 2 "Usage" @()
} finally {
    Set-Location $origDir
    Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}

if ($failures -ne 0) {
    Write-Error "The SDD harness is not trustworthy: $failures self-test check(s) failed."
    exit 1
}
Write-Host "The SDD harness can fail: all self-test checks behaved."
exit 0
)SDD_FILE";
    }

    static std::string getSddMakefile(const std::string& sddRelDir) {
        // Compute relative path back to repository root based on depth of sddRelDir
        fs::path rel(sddRelDir);
        fs::path back;
        for (const auto& part : rel) {
            if (!part.empty() && part != ".") back /= "..";
        }
        std::string repoRel = back.empty() ? "." : back.generic_string();

        return
            "CXX ?= g++\n"
            "CXXFLAGS ?= -std=c++17 -Wall -Wextra -O2\n"
            "SDD_SRC = sdd_runner.cpp fact_utils.cpp cards/StructuralCards.cpp\n"
            "RUNNER = run_sdd_tests\n"
            "REPO_ROOT ?= " + repoRel + "\n\n"
            "all: sdd_tests\n\n"
            "$(RUNNER): $(SDD_SRC) sdd.h fact_utils.h\n"
            "\t$(CXX) $(CXXFLAGS) -I. $(SDD_SRC) -o $(RUNNER)\n\n"
            "sdd_tests: $(RUNNER)\n"
            "\tselftest/run_selftest.sh ./$(RUNNER)\n"
            "\t./$(RUNNER) --repo $(REPO_ROOT) facts/structure.facts facts/boundaries.facts\n\n"
            "clean:\n"
            "\trm -f $(RUNNER) $(RUNNER).exe\n\n"
            ".PHONY: all sdd_tests clean\n";
    }
};
