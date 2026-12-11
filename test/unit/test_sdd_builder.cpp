#include "../../src/components/sdd_builder.hpp"
#include "../mini_test.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

fs::path makeTempRepo(const std::string& suffix) {
    auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    fs::path dir = fs::temp_directory_path() / ("quanta_occipita_test_" + suffix + "_" + std::to_string(stamp));
    fs::create_directories(dir);
    return dir;
}

void writeText(const fs::path& p, const std::string& content) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary);
    out << content;
}

std::string readText(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

} // namespace

TEST(RepoAnalyzerDetectsCppStructure) {
    fs::path repo = makeTempRepo("cpp");
    writeText(repo / "README.md", "# SampleCpp\n\n## Features\n- Fast\n\n## Usage\nRun it.\n");
    writeText(repo / "Makefile", "all:\n\techo ok\n\nclean:\n\trm -f a.out\n");
    writeText(repo / "src" / "Widget.hpp",
              "#pragma once\n#include <memory>\nclass Widget {\npublic:\n    virtual ~Widget() = default;\nprivate:\n    struct Impl;\n    std::unique_ptr<Impl> impl_;\n};\n");
    writeText(repo / "src" / "main.cpp", "int main() { return 0; }\n");

    RepoProfile profile = RepoAnalyzer::analyze(repo);
    EXPECT_TRUE(profile.hasMakefile);
    EXPECT_TRUE(profile.hasReadme);
    EXPECT_EQ(profile.headers.size(), static_cast<size_t>(1));
    EXPECT_STR_EQ(profile.headers[0].guardStyle, "pragma_once");
    EXPECT_TRUE(profile.headers[0].hasVirtualDestructor);
    EXPECT_STR_EQ(profile.headers[0].virtualClassName, "Widget");
    EXPECT_TRUE(profile.headers[0].hasPimpl);
    EXPECT_TRUE(profile.makefileTargets.size() >= 2);
    EXPECT_TRUE(profile.readmeSections.size() >= 2);

    fs::remove_all(repo);
}

TEST(SddBuilderGeneratesCompleteSuiteForPolyglotRepo) {
    fs::path repo = makeTempRepo("node_py");
    writeText(repo / "README.md", "# PolyRepo\n\n## Overview\nMixed repo.\n");
    writeText(repo / "package.json", "{\"name\": \"poly-repo\", \"version\": \"1.0.0\"}\n");
    writeText(repo / "src" / "app.py", "print('hello')\n");

    Config cfg;
    cfg.quiet = true;
    std::vector<std::string> log;
    SddBuilder builder(cfg, log);
    builder.buildForRepository(repo);

    EXPECT_TRUE(fs::is_regular_file(repo / "test" / "sdd" / "sdd.h"));
    EXPECT_TRUE(fs::is_regular_file(repo / "test" / "sdd" / "fact_utils.h"));
    EXPECT_TRUE(fs::is_regular_file(repo / "test" / "sdd" / "fact_utils.cpp"));
    EXPECT_TRUE(fs::is_regular_file(repo / "test" / "sdd" / "sdd_runner.cpp"));
    EXPECT_TRUE(fs::is_regular_file(repo / "test" / "sdd" / "cards" / "StructuralCards.cpp"));
    EXPECT_TRUE(fs::is_regular_file(repo / "test" / "sdd" / "facts" / "structure.facts"));
    EXPECT_TRUE(fs::is_regular_file(repo / "test" / "sdd" / "facts" / "boundaries.facts"));
    EXPECT_TRUE(fs::is_regular_file(repo / "test" / "sdd" / "selftest" / "run_selftest.sh"));
    EXPECT_TRUE(fs::is_regular_file(repo / "test" / "sdd" / "selftest" / "run_selftest.ps1"));
    EXPECT_TRUE(fs::is_regular_file(repo / "test" / "sdd" / "Makefile"));
    EXPECT_TRUE(fs::is_regular_file(repo / "test" / "sdd" / "sorrel_checkins.md"));
    EXPECT_TRUE(fs::is_regular_file(repo / "test" / "sdd" / "sorrel_checkouts.md"));

    std::string facts = readText(repo / "test" / "sdd" / "facts" / "structure.facts");
    EXPECT_TRUE(facts.find("Card: repo_json_has_key") != std::string::npos);
    EXPECT_TRUE(facts.find("Is Extension = .py") != std::string::npos);

    fs::remove_all(repo);
}

TEST(SddBuilderDryRunWritesNothing) {
    fs::path repo = makeTempRepo("dryrun");
    writeText(repo / "README.md", "# DryRepo\n");

    Config cfg;
    cfg.quiet = true;
    cfg.dryRun = true;
    std::vector<std::string> log;
    SddBuilder builder(cfg, log);
    builder.buildForRepository(repo);

    EXPECT_TRUE(!fs::exists(repo / "test" / "sdd"));
    EXPECT_TRUE(!log.empty());

    fs::remove_all(repo);
}

TEST(SddBuilderWiresMakefileOnce) {
    fs::path repo = makeTempRepo("mk");
    writeText(repo / "Makefile", "all:\n\techo build\n");

    Config cfg;
    cfg.quiet = true;
    cfg.wireMakefile = true;
    std::vector<std::string> log;
    SddBuilder builder(cfg, log);
    builder.buildForRepository(repo);
    builder.buildForRepository(repo);

    std::string mk = readText(repo / "Makefile");
    size_t first = mk.find("sdd_tests:");
    EXPECT_TRUE(first != std::string::npos);
    size_t second = mk.find("sdd_tests:", first + 1);
    EXPECT_TRUE(second == std::string::npos);

    fs::remove_all(repo);
}

int main() {
    return MiniTest::runAll();
}
