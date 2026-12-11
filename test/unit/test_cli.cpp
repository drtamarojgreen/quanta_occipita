#include "../../src/cli.hpp"
#include "../mini_test.hpp"
#include <vector>

TEST(CLIBasicParsing) {
    CLI cli;
    char* argv[] = {(char*)"quanta", (char*)"--module", (char*)"TestMod", (char*)"--dry-run"};
    Config cfg = cli.parse(4, argv);

    EXPECT_STR_EQ(cfg.moduleName, "TestMod");
    EXPECT_TRUE(cfg.dryRun);
}

TEST(CLIHelpFlag) {
    CLI cli;
    char* argv[] = {(char*)"quanta", (char*)"--help"};
    Config cfg = cli.parse(2, argv);
    EXPECT_TRUE(cfg.showHelp);
}

TEST(CLIVersionFlag) {
    CLI cli;
    char* argv[] = {(char*)"quanta", (char*)"-v"};
    Config cfg = cli.parse(2, argv);
    EXPECT_TRUE(cfg.showVersion);
}

TEST(CLIValidation) {
    CLI cli;
    EXPECT_TRUE(cli.validateModuleName("Valid_Name_123"));
    EXPECT_TRUE(!cli.validateModuleName("123Invalid"));
    EXPECT_TRUE(!cli.validateModuleName("Invalid-Name"));
}

TEST(CLISddRepoFlags) {
    CLI cli;
    char* argv[] = {
        (char*)"quanta",
        (char*)"--sdd-repo", (char*)"/tmp/some_repo",
        (char*)"--sdd-dir", (char*)"tests/structural_sdd",
        (char*)"--wire-makefile",
        (char*)"--run-sdd"
    };
    Config cfg = cli.parse(7, argv);
    EXPECT_STR_EQ(cfg.sddRepoPath, "/tmp/some_repo");
    EXPECT_STR_EQ(cfg.sddDir, "tests/structural_sdd");
    EXPECT_TRUE(cfg.wireMakefile);
    EXPECT_TRUE(cfg.runSdd);
}

TEST(CLISddAliasesAndNoSdd) {
    CLI cli;
    char* argv1[] = {(char*)"quanta", (char*)"--add-sdd", (char*)"./repoA", (char*)"--no-sdd"};
    Config cfg1 = cli.parse(4, argv1);
    EXPECT_STR_EQ(cfg1.sddRepoPath, "./repoA");
    EXPECT_TRUE(cfg1.noSdd);

    char* argv2[] = {(char*)"quanta", (char*)"--build-sdd", (char*)"./repoB"};
    Config cfg2 = cli.parse(3, argv2);
    EXPECT_STR_EQ(cfg2.sddRepoPath, "./repoB");
}

int main() {
    return MiniTest::runAll();
}
