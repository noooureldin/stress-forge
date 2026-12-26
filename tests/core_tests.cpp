#include "stressforge/core.hpp"
#include "stressforge/paths.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void test_tokens_match() {
    require(stressforge::tokens_match("1  2\n", "1\n2"), "whitespace tokens should match");
    require(!stressforge::tokens_match("1 2", "1 3"), "different tokens should not match");
    require(stressforge::tokens_match("1.0000001", "1", 1e-6),
            "epsilon should allow close numeric tokens");
    require(!stressforge::tokens_match("1.1", "1", 1e-6),
            "epsilon should reject distant numeric tokens");
    require(stressforge::tokens_match("inf", "infinity", 1e-6),
            "equivalent positive infinities should match");
    require(stressforge::tokens_match("-inf", "-infinity", 1e-6),
            "equivalent negative infinities should match");
    require(!stressforge::tokens_match("inf", "-infinity", 1e-6),
            "infinities with different signs should not match");
}

void test_path_extensions() {
    require(stressforge::paths::extension("solution.CPP") == ".cpp",
            "source extensions should be case-insensitive");
    require(stressforge::paths::stem("solution.CPP") == "solution",
            "uppercase extensions should not affect the file stem");
    require(stressforge::paths::extension(".hidden") == "",
            "a leading dot should not be treated as an extension");
}

void test_files_with_extension() {
    stressforge::TemporaryDirectory directory;
    const std::string input_path = stressforge::paths::join(directory.path(), "case.IN");
    {
        std::ofstream input(input_path);
        require(static_cast<bool>(input), "test input file should be created");
    }
    const auto files = stressforge::paths::files_with_extension(directory.path(), ".in");
    require(files.size() == 1 && stressforge::paths::filename(files.front()) == "case.IN",
            "regression file discovery should match uppercase extensions");
}

void test_shrink() {
    const std::string input = "5\n1 7 3 9 2\n";
    const auto result = stressforge::shrink(input, [](const std::string& candidate) {
        const auto first_line_end = candidate.find_first_of("\r\n");
        if (first_line_end == std::string::npos) {
            return false;
        }
        const std::string count = candidate.substr(0, first_line_end);
        std::size_t parsed = 0;
        int size = 0;
        try {
            size = std::stoi(count, &parsed);
        } catch (const std::exception&) {
            return false;
        }
        if (parsed != count.size()) {
            return false;
        }
        std::istringstream tokens(candidate.substr(first_line_end));
        int value = 0;
        int values = 0;
        bool has_seven = false;
        while (tokens >> value) {
            ++values;
            has_seven = has_seven || value == 7;
        }
        return size == values && has_seven;
    });
    require(result.input == "1\n7\n", "shrinker should preserve valid length-prefixed input");
    require(result.evaluations > 0, "shrinker should report its evaluations");
}

void test_shrink_budget() {
    int calls = 0;
    const auto result = stressforge::shrink(
        "1\n2\n3\n4\n5\n6\n7\n8\n9\n",
        [&calls](const std::string& candidate) {
            ++calls;
            return candidate.find("7") != std::string::npos;
        },
        3);
    require(result.evaluations <= 3 && calls <= 3, "shrinker must respect its test budget");

    bool rejected_negative_budget = false;
    try {
        stressforge::shrink("input", [](const std::string&) { return true; }, -1);
    } catch (const std::invalid_argument&) {
        rejected_negative_budget = true;
    }
    require(rejected_negative_budget, "shrinker should reject a negative test budget");
}

}  // namespace

int main() {
    try {
        test_tokens_match();
        test_path_extensions();
        test_files_with_extension();
        test_shrink();
        test_shrink_budget();
    } catch (const std::exception& error) {
        std::cerr << "test failure: " << error.what() << '\n';
        return 1;
    }
    std::cout << "core tests passed\n";
    return 0;
}
