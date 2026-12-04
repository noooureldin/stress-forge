#include "stressforge/core.hpp"
#include "stressforge/paths.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace stressforge {
namespace {

std::vector<std::string> split_flags(const std::string& flags) {
    std::istringstream input(flags);
    std::vector<std::string> result;
    std::string flag;
    while (input >> flag) {
        result.push_back(flag);
    }
    return result;
}

std::string content_key(const std::string& source,
                        const std::string& standard,
                        const std::string& flags) {
    std::ifstream file(source, std::ios::binary);
    if (!file) {
        throw std::runtime_error("cannot read source file: " + source);
    }

    // FNV-1a is used as a compact cache key; source bytes and compiler options both matter.
    unsigned long long hash = 14695981039346656037ULL;
    auto add_byte = [&hash](unsigned char value) {
        hash ^= value;
        hash *= 1099511628211ULL;
    };
    char ch;
    while (file.get(ch)) {
        add_byte(static_cast<unsigned char>(ch));
    }
    for (unsigned char value : standard + flags) {
        add_byte(value);
    }
    std::ostringstream result;
    result << std::hex << std::setw(16) << std::setfill('0') << hash;
    return result.str();
}

}  // namespace

Program Program::prepare(const std::string& source,
                         const std::string& build_dir,
                         const std::string& standard,
                         const std::string& flags) {
    if (!paths::exists(source)) {
        throw std::runtime_error("file not found: " + source);
    }
    const std::string path = paths::absolute(source);
    const std::string file_extension = paths::extension(path);

    Program program;
    program.path_ = path;
    if (file_extension == ".cpp" || file_extension == ".cc" || file_extension == ".cxx") {
        paths::create_directories(build_dir);
        const std::string absolute_build = paths::absolute(build_dir);
        const std::string key = content_key(path, standard, flags);
        std::string executable =
            paths::join(absolute_build, paths::stem(path) + "." + key);
#ifdef _WIN32
        executable += ".exe";
#endif
        if (!paths::exists(executable)) {
            std::vector<std::string> compile_command{
                "g++", "-std=" + standard
            };
            const auto extra_flags = split_flags(flags);
            compile_command.insert(compile_command.end(), extra_flags.begin(), extra_flags.end());
            compile_command.push_back("-o");
            compile_command.push_back(executable);
            compile_command.push_back(path);
            const ProcessResult compile = run_process(compile_command, "", 120.0);
            if (!compile.started || compile.exit_code != 0 || !compile.error.empty()) {
                std::string detail = compile.err;
                if (!compile.error.empty()) {
                    detail += compile.error + "\n";
                }
                throw std::runtime_error("failed to compile " + source + ":\n" + detail);
            }
        }
        program.command_.push_back(executable);
    } else if (file_extension == ".py") {
        const char* configured_python = std::getenv("STRESSFORGE_PYTHON");
        if (configured_python && *configured_python) {
            program.command_.push_back(configured_python);
        } else {
#ifdef _WIN32
            program.command_.push_back("py");
            program.command_.push_back("-3");
#else
            program.command_.push_back("python3");
#endif
        }
        program.command_.push_back(path);
    } else {
        program.command_.push_back(path);
    }
    return program;
}

RunResult Program::run(const std::string& input,
                       const std::vector<std::string>& args,
                       double timeout_seconds,
                       int memory_limit_mb) const {
    std::vector<std::string> command = command_;
    command.insert(command.end(), args.begin(), args.end());
    const ProcessResult process =
        run_process(command, input, timeout_seconds, memory_limit_mb);

    RunResult result;
    result.out = process.out;
    result.err = process.err;
    result.elapsed_seconds = process.elapsed_seconds;
    result.exit_code = process.exit_code;
    if (!process.error.empty()) {
        result.status = "RE";
        result.err += process.error;
    } else if (process.timed_out) {
        result.status = "TLE";
    } else if (!process.started || process.exit_code != 0) {
        result.status = result.err.find("bad_alloc") != std::string::npos ||
                                result.err.find("Cannot allocate") != std::string::npos
                            ? "MLE"
                            : "RE";
    } else {
        result.status = "OK";
    }
    return result;
}

}  // namespace stressforge
