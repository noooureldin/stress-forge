#include "stressforge/core.hpp"
#include "stressforge/paths.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdlib>
#include <cmath>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <type_traits>

namespace {

constexpr const char* VERSION = "0.2.0";

struct Options {
    std::string solution;
    std::string brute;
    std::string generator;
    bool has_generator = false;
    std::string checker;
    std::string validator;
    std::string regression_dir;
    std::string output_dir = "stress_out";
    std::string standard = "c++17";
    std::string flags = "-O2";
    int tests = 1000;
    long long first_seed = 1;
    double time_limit = 2.0;
    int memory_limit_mb = 256;
    int jobs = static_cast<int>(std::thread::hardware_concurrency());
    int max_shrink_tests = 2000;
    double epsilon = 0.0;
    bool tests_were_set = false;
    bool no_shrink = false;
};

struct Case {
    long long seed = -1;
    std::string verdict = "OK";
    std::string input;
    std::string got;
    std::string expected;
    std::string detail;
    double solution_seconds = 0.0;
    std::string input_name;
};

void print_help() {
    std::cout
        << "usage: stressforge [options] SOL BRUTE [GEN]\n\n"
        << "Stress-test a solution against a brute force and shrink counterexamples.\n\n"
        << "SOL and BRUTE accept C++ source, Python scripts, or executable files.\n"
        << "GEN is optional when --regression-dir is provided.\n\n"
        << "options:\n"
        << "  -n, --tests N          number of generated tests (default 1000 with GEN)\n"
        << "      --regression-dir D run sorted *.in files before generated tests\n"
        << "      --seed N            first generator seed (default 1)\n"
        << "      --tl SECONDS        solution time limit (default 2)\n"
        << "      --ml MB             memory limit (default 256; POSIX only, 0 disables)\n"
        << "  -j, --jobs N            parallel generated tests\n"
        << "      --checker FILE      custom checker: checker input got expected\n"
        << "      --validator FILE    reject invalid inputs during testing and shrinking\n"
        << "      --eps VALUE         relative floating-point tolerance\n"
        << "      --std STANDARD      C++ standard (default c++17)\n"
        << "      --flags FLAGS       C++ compiler flags (default -O2)\n"
        << "      --no-shrink         keep the original failing input\n"
        << "      --max-shrink-tests N maximum shrink evaluations (default 2000)\n"
        << "  -o, --out DIR           output directory (default stress_out)\n"
        << "  -V, --version           show version\n";
}

std::string next_value(int& index, int argc, char** argv, const std::string& option) {
    if (index + 1 >= argc) {
        throw std::invalid_argument("missing value for " + option);
    }
    return argv[++index];
}

template <typename Number>
Number parse_number(const std::string& text, const std::string& option) {
    std::size_t used = 0;
    try {
        if constexpr (std::is_floating_point<Number>::value) {
            const double parsed = std::stod(text, &used);
            if (used != text.size() || !std::isfinite(parsed)) {
                throw std::invalid_argument("invalid value");
            }
            return static_cast<Number>(parsed);
        } else {
            const long long parsed = std::stoll(text, &used);
            if (used != text.size() ||
                parsed < static_cast<long long>(std::numeric_limits<Number>::min()) ||
                parsed > static_cast<long long>(std::numeric_limits<Number>::max())) {
                throw std::invalid_argument("invalid value");
            }
            return static_cast<Number>(parsed);
        }
    } catch (const std::exception&) {
        throw std::invalid_argument("invalid value for " + option + ": " + text);
    }
}

Options parse_options(int argc, char** argv) {
    Options options;
    if (options.jobs <= 0) {
        options.jobs = 1;
    }
    std::vector<std::string> positional;
    bool positional_only = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (positional_only) {
            positional.push_back(arg);
        } else if (arg == "--") {
            positional_only = true;
        } else if (arg == "-h" || arg == "--help") {
            print_help();
            std::exit(0);
        } else if (arg == "-V" || arg == "--version") {
            std::cout << VERSION << '\n';
            std::exit(0);
        } else if (arg == "-n" || arg == "--tests") {
            options.tests = parse_number<int>(next_value(i, argc, argv, arg), arg);
            options.tests_were_set = true;
        } else if (arg == "--seed") {
            options.first_seed = parse_number<long long>(next_value(i, argc, argv, arg), arg);
        } else if (arg == "--tl") {
            options.time_limit = parse_number<double>(next_value(i, argc, argv, arg), arg);
        } else if (arg == "--ml") {
            options.memory_limit_mb = parse_number<int>(next_value(i, argc, argv, arg), arg);
        } else if (arg == "-j" || arg == "--jobs") {
            options.jobs = parse_number<int>(next_value(i, argc, argv, arg), arg);
        } else if (arg == "--checker") {
            options.checker = next_value(i, argc, argv, arg);
        } else if (arg == "--validator") {
            options.validator = next_value(i, argc, argv, arg);
        } else if (arg == "--regression-dir") {
            options.regression_dir = next_value(i, argc, argv, arg);
        } else if (arg == "--eps") {
            options.epsilon = parse_number<double>(next_value(i, argc, argv, arg), arg);
        } else if (arg == "--std") {
            options.standard = next_value(i, argc, argv, arg);
        } else if (arg == "--flags") {
            options.flags = next_value(i, argc, argv, arg);
        } else if (arg == "--no-shrink") {
            options.no_shrink = true;
        } else if (arg == "--max-shrink-tests") {
            options.max_shrink_tests =
                parse_number<int>(next_value(i, argc, argv, arg), arg);
        } else if (arg == "-o" || arg == "--out") {
            options.output_dir = next_value(i, argc, argv, arg);
        } else if (!arg.empty() && arg[0] == '-') {
            throw std::invalid_argument("unknown option: " + arg);
        } else {
            positional.push_back(arg);
        }
    }

    if (positional.size() < 2 || positional.size() > 3) {
        throw std::invalid_argument("expected SOL BRUTE and optional GEN");
    }
    options.solution = positional[0];
    options.brute = positional[1];
    if (positional.size() == 3) {
        options.generator = positional[2];
        options.has_generator = true;
    }
    if (options.tests < 0) {
        throw std::invalid_argument("--tests must be non-negative");
    }
    if (options.jobs < 1) {
        throw std::invalid_argument("--jobs must be at least 1");
    }
    if (options.time_limit <= 0.0) {
        throw std::invalid_argument("--tl must be greater than 0");
    }
    if (options.memory_limit_mb < 0) {
        throw std::invalid_argument("--ml must be non-negative");
    }
    if (options.epsilon < 0.0) {
        throw std::invalid_argument("--eps must be non-negative");
    }
    if (options.max_shrink_tests < 0) {
        throw std::invalid_argument("--max-shrink-tests must be non-negative");
    }
    if (!options.has_generator && options.tests_were_set && options.tests > 0) {
        throw std::invalid_argument("GEN is required when --tests is greater than 0");
    }
    if (!options.has_generator && !options.tests_were_set) {
        options.tests = 0;
    }
    return options;
}

std::vector<std::string> find_regression_inputs(const Options& options) {
    std::vector<std::string> files;
    if (options.regression_dir.empty()) {
        return files;
    }
    if (!stressforge::paths::is_directory(options.regression_dir)) {
        throw std::invalid_argument("regression directory does not exist: " +
                                    options.regression_dir);
    }
    files = stressforge::paths::files_with_extension(options.regression_dir, ".in");
    std::sort(files.begin(), files.end(), [](const auto& left, const auto& right) {
        std::string a = stressforge::paths::filename(left);
        std::string b = stressforge::paths::filename(right);
        std::transform(a.begin(), a.end(), a.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        std::transform(b.begin(), b.end(), b.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        const std::string left_name = stressforge::paths::filename(left);
        const std::string right_name = stressforge::paths::filename(right);
        return a == b ? left_name < right_name : a < b;
    });
    if (files.empty()) {
        throw std::invalid_argument("no .in files found in regression directory: " +
                                    options.regression_dir);
    }
    return files;
}

Case judge(const stressforge::Program& solution,
           const stressforge::Program& brute,
           const stressforge::Checker& checker,
           const std::optional<stressforge::Program>& validator,
           const Options& options,
           const std::string& input,
           long long seed = -1,
           const std::string& input_name = "") {
    if (validator) {
        const auto validation = validator->run(input, {}, 10.0);
        if (validation.status != "OK") {
            Case result;
            result.seed = seed;
            result.verdict = "INVALID";
            result.input = input;
            result.detail = "validator " + validation.status;
            if (!validation.err.empty()) {
                result.detail += ": " + validation.err.substr(0, 200);
            }
            result.input_name = input_name;
            return result;
        }
    }
    const auto expected = brute.run(input, {}, options.time_limit * 10.0,
                                    options.memory_limit_mb);
    if (expected.status != "OK") {
        Case result;
        result.seed = seed;
        result.verdict = "BRUTEFAIL";
        result.input = input;
        result.detail = "brute " + expected.status + ": " + expected.err.substr(0, 200);
        result.input_name = input_name;
        return result;
    }
    const auto got = solution.run(input, {}, options.time_limit, options.memory_limit_mb);
    if (got.status != "OK") {
        Case result;
        result.seed = seed;
        result.verdict = got.status;
        result.input = input;
        result.got = got.out;
        result.expected = expected.out;
        result.detail = got.err.substr(0, 200);
        result.solution_seconds = got.elapsed_seconds;
        result.input_name = input_name;
        return result;
    }
    Case result;
    result.seed = seed;
    result.input = input;
    result.got = got.out;
    result.expected = expected.out;
    result.solution_seconds = got.elapsed_seconds;
    result.input_name = input_name;
    result.verdict = checker.ok(input, got.out, expected.out) ? "OK" : "WA";
    return result;
}

Case run_generated_case(const stressforge::Program& solution,
                        const stressforge::Program& brute,
                        const stressforge::Program& generator,
                        const stressforge::Checker& checker,
                        const std::optional<stressforge::Program>& validator,
                        const Options& options,
                        long long seed) {
    const auto generated = generator.run({}, {std::to_string(seed)}, 10.0);
    if (generated.status != "OK") {
        Case result;
        result.seed = seed;
        result.verdict = "GENFAIL";
        result.detail = "generator " + generated.status + ": " +
                        generated.err.substr(0, 200);
        return result;
    }
    return judge(solution, brute, checker, validator, options, generated.out, seed);
}

void write_text(const std::string& path, const std::string& text) {
    std::ofstream output(path, std::ios::binary);
    if (!output || !(output << text)) {
        throw std::runtime_error("cannot write output file: " + path);
    }
}

void save_failure(const Options& options,
                  const Case& failure,
                  const Case& final_case,
                  const std::string& minimal_input,
                  int evaluations,
                  int tests_run,
                  double elapsed) {
    stressforge::paths::create_directories(options.output_dir);
    write_text(stressforge::paths::join(options.output_dir, "fail.in"), failure.input);
    write_text(stressforge::paths::join(options.output_dir, "min.in"), minimal_input);
    write_text(stressforge::paths::join(options.output_dir, "min.got"), final_case.got);
    write_text(stressforge::paths::join(options.output_dir, "min.expected"),
               final_case.expected);

    std::ostringstream report;
    report << "{\n"
           << "  \"verdict\": \"" << stressforge::json_escape(failure.verdict) << "\",\n"
           << "  \"seed\": ";
    if (failure.input_name.empty()) {
        report << failure.seed;
    } else {
        report << "null";
    }
    report << ",\n"
           << "  \"input_file\": ";
    if (failure.input_name.empty()) {
        report << "null";
    } else {
        report << "\"" << stressforge::json_escape(failure.input_name) << "\"";
    }
    report << ",\n"
           << "  \"tests_run\": " << tests_run << ",\n"
           << "  \"original_size\": " << failure.input.size() << ",\n"
           << "  \"minimal_size\": " << minimal_input.size() << ",\n"
           << "  \"shrink_evaluations\": " << evaluations << ",\n"
           << "  \"elapsed_s\": " << std::fixed << std::setprecision(3) << elapsed << "\n"
           << "}\n";
    write_text(stressforge::paths::join(options.output_dir, "report.json"), report.str());
}

int run(int argc, char** argv) {
    const Options options = parse_options(argc, argv);
    const auto regression_files = find_regression_inputs(options);
    if (!options.has_generator && regression_files.empty()) {
        throw std::invalid_argument("provide GEN or --regression-dir with at least one .in file");
    }
    if (options.has_generator &&
        options.first_seed > std::numeric_limits<long long>::max() - options.tests) {
        throw std::invalid_argument("seed range exceeds supported integer range");
    }

    const std::string build_dir = stressforge::paths::join(options.output_dir, ".build");
    const auto solution = stressforge::Program::prepare(
        options.solution, build_dir, options.standard, options.flags);
    const auto brute = stressforge::Program::prepare(
        options.brute, build_dir, options.standard, options.flags);
    std::optional<stressforge::Program> generator;
    if (options.has_generator) {
        generator = stressforge::Program::prepare(
            options.generator, build_dir, options.standard, options.flags);
    }
    std::optional<stressforge::Program> custom_checker;
    if (!options.checker.empty()) {
        custom_checker = stressforge::Program::prepare(
            options.checker, build_dir, options.standard, options.flags);
    }
    std::optional<stressforge::Program> validator;
    if (!options.validator.empty()) {
        validator = stressforge::Program::prepare(
            options.validator, build_dir, options.standard, options.flags);
    }
    const stressforge::Checker checker(custom_checker, options.epsilon);

    const auto started = std::chrono::steady_clock::now();
    int tests_run = 0;
    double slowest_solution = 0.0;
    std::optional<Case> failure;
    for (const auto& path : regression_files) {
        std::ifstream input_file(path, std::ios::binary);
        if (!input_file) {
            throw std::runtime_error("cannot read regression input: " + path);
        }
        std::string input((std::istreambuf_iterator<char>(input_file)),
                          std::istreambuf_iterator<char>());
        Case result = judge(solution, brute, checker, validator, options, input, -1,
                            stressforge::paths::filename(path));
        ++tests_run;
        slowest_solution = std::max(slowest_solution, result.solution_seconds);
        if (result.verdict != "OK") {
            failure = std::move(result);
            break;
        }
    }

    if (!failure && generator) {
        int completed = 0;
        const int batch_size = options.jobs;
        while (completed < options.tests && !failure) {
            const int count = std::min(batch_size, options.tests - completed);
            std::vector<std::future<Case>> pending;
            pending.reserve(static_cast<std::size_t>(count));
            for (int offset = 0; offset < count; ++offset) {
                const long long seed = options.first_seed + completed + offset;
                pending.push_back(std::async(
                    std::launch::async,
                    [&, seed] {
                        return run_generated_case(solution, brute, *generator, checker,
                                                  validator, options, seed);
                    }));
            }
            std::vector<Case> results;
            results.reserve(pending.size());
            for (auto& item : pending) {
                results.push_back(item.get());
            }
            for (auto& result : results) {
                ++tests_run;
                slowest_solution = std::max(slowest_solution, result.solution_seconds);
                if (result.verdict != "OK") {
                    failure = std::move(result);
                    break;
                }
            }
            completed += count;
        }
    }

    const double elapsed = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - started).count();
    if (!failure) {
        std::cout << "PASS: " << tests_run << " tests passed ("
                  << std::fixed << std::setprecision(1) << elapsed
                  << "s, slowest solution run " << std::setprecision(0)
                  << slowest_solution * 1000.0 << " ms)\n";
        return 0;
    }

    const Case& failed = *failure;
    const std::string location = failed.input_name.empty()
                                     ? "on seed " + std::to_string(failed.seed)
                                     : "in " + failed.input_name;
    std::cout << "FAIL: " << failed.verdict << ' ' << location;
    if (!failed.detail.empty()) {
        std::cout << "  " << failed.detail;
    }
    std::cout << '\n';
    if (failed.verdict == "GENFAIL" || failed.verdict == "BRUTEFAIL" ||
        failed.verdict == "INVALID") {
        return 3;
    }

    std::string minimal_input = failed.input;
    int evaluations = 0;
    if (!options.no_shrink) {
        const auto reduced = stressforge::shrink(
            failed.input,
            [&](const std::string& candidate) {
                return judge(solution, brute, checker, validator, options, candidate).verdict ==
                       failed.verdict;
            },
            options.max_shrink_tests);
        minimal_input = reduced.input;
        evaluations = reduced.evaluations;
        std::cout << "  shrunk " << failed.input.size() << " -> " << minimal_input.size()
                  << " chars in " << evaluations << " evaluations\n";
    }

    const Case final_case =
        judge(solution, brute, checker, validator, options, minimal_input);
    save_failure(options, failed, final_case, minimal_input, evaluations, tests_run, elapsed);
    std::cout << "\nminimal input:\n" << minimal_input;
    if (!minimal_input.empty() && minimal_input.back() != '\n') {
        std::cout << '\n';
    }
    if (final_case.verdict == "WA") {
        std::cout << "expected: " << final_case.expected.substr(0, 200) << '\n'
                  << "got:      " << final_case.got.substr(0, 200) << '\n';
    }
    std::cout << "\nartifacts in " << options.output_dir << "/\n";
    return 1;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::invalid_argument& error) {
        std::cerr << "argument error: " << error.what() << "\nTry --help for usage.\n";
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 2;
    }
}
