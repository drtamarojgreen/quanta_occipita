#ifndef FACT_UTILS_H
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
