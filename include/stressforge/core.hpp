#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace stressforge {

struct ProcessResult {
    bool started = false;
    bool timed_out = false;
    int exit_code = -1;
    double elapsed_seconds = 0.0;
    std::string out;
    std::string err;
    std::string error;
};

class TemporaryDirectory {
public:
    TemporaryDirectory();
    ~TemporaryDirectory();

    TemporaryDirectory(const TemporaryDirectory&) = delete;
    TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;

    const std::string& path() const;

private:
    std::string path_;
};

ProcessResult run_process(const std::vector<std::string>& command,
                          const std::string& input,
                          double timeout_seconds,
                          int memory_limit_mb = 0);

struct RunResult {
    std::string status = "RE";
    std::string out;
    std::string err;
    double elapsed_seconds = 0.0;
    int exit_code = -1;
};

class Program {
public:
    static Program prepare(const std::string& source,
                           const std::string& build_dir,
                           const std::string& standard = "c++17",
                           const std::string& flags = "-O2");

    RunResult run(const std::string& input = {},
                  const std::vector<std::string>& args = {},
                  double timeout_seconds = 2.0,
                  int memory_limit_mb = 0) const;

private:
    std::string path_;
    std::vector<std::string> command_;
};

bool tokens_match(const std::string& got, const std::string& expected, double eps = 0.0);

class Checker {
public:
    explicit Checker(std::optional<Program> custom = std::nullopt, double eps = 0.0);
    bool ok(const std::string& input,
            const std::string& got,
            const std::string& expected) const;

private:
    std::optional<Program> custom_;
    double eps_;
};

struct ShrinkResult {
    std::string input;
    int evaluations = 0;
};

ShrinkResult shrink(const std::string& input,
                    const std::function<bool(const std::string&)>& still_fails,
                    int max_tests = 2000);

std::string json_escape(const std::string& value);

}  // namespace stressforge
