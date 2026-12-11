#ifndef SDD_H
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
