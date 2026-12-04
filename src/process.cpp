#include "stressforge/core.hpp"
#include "stressforge/paths.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace stressforge {
namespace {

std::string read_text_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("cannot read temporary output: " + path);
    }
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

void write_text_file(const std::string& path, const std::string& value) {
    std::ofstream file(path, std::ios::binary);
    if (!file || !(file << value)) {
        throw std::runtime_error("cannot write temporary input: " + path);
    }
}

#ifdef _WIN32
std::string quote_windows_argument(const std::string& argument) {
    if (argument.find_first_of(" \t\n\v\"") == std::string::npos) {
        return argument;
    }

    std::string quoted = "\"";
    std::size_t backslashes = 0;
    for (char ch : argument) {
        if (ch == '\\') {
            ++backslashes;
        } else if (ch == '"') {
            quoted.append(backslashes * 2 + 1, '\\');
            quoted += '"';
            backslashes = 0;
        } else {
            quoted.append(backslashes, '\\');
            quoted += ch;
            backslashes = 0;
        }
    }
    quoted.append(backslashes * 2, '\\');
    quoted += '"';
    return quoted;
}

std::string windows_command_line(const std::vector<std::string>& command) {
    std::ostringstream result;
    for (std::size_t i = 0; i < command.size(); ++i) {
        if (i != 0) {
            result << ' ';
        }
        result << quote_windows_argument(command[i]);
    }
    return result.str();
}
#endif

}  // namespace

TemporaryDirectory::TemporaryDirectory() {
    path_ = paths::make_temp_directory();
}

TemporaryDirectory::~TemporaryDirectory() {
    paths::remove_tree(path_);
}

const std::string& TemporaryDirectory::path() const {
    return path_;
}

ProcessResult run_process(const std::vector<std::string>& command,
                          const std::string& input,
                          double timeout_seconds,
                          int memory_limit_mb) {
    ProcessResult result;
    if (command.empty()) {
        result.error = "empty process command";
        return result;
    }

    TemporaryDirectory temporary;
    const std::string stdin_path = paths::join(temporary.path(), "stdin");
    const std::string stdout_path = paths::join(temporary.path(), "stdout");
    const std::string stderr_path = paths::join(temporary.path(), "stderr");
    write_text_file(stdin_path, input);
    write_text_file(stdout_path, "");
    write_text_file(stderr_path, "");
    const auto started_at = std::chrono::steady_clock::now();

#ifdef _WIN32
    static std::mutex launch_mutex;
    (void)memory_limit_mb;
    PROCESS_INFORMATION process{};
    BOOL created = FALSE;
    DWORD create_error = ERROR_SUCCESS;
    {
        const std::lock_guard<std::mutex> launch_lock(launch_mutex);
        SECURITY_ATTRIBUTES security{};
        security.nLength = sizeof(security);
        security.bInheritHandle = TRUE;

        HANDLE stdin_handle = CreateFileA(stdin_path.c_str(), GENERIC_READ,
                                          FILE_SHARE_READ, &security, OPEN_EXISTING,
                                          FILE_ATTRIBUTE_NORMAL, nullptr);
        HANDLE stdout_handle = CreateFileA(stdout_path.c_str(), GENERIC_WRITE,
                                           FILE_SHARE_READ, &security, CREATE_ALWAYS,
                                           FILE_ATTRIBUTE_NORMAL, nullptr);
        HANDLE stderr_handle = CreateFileA(stderr_path.c_str(), GENERIC_WRITE,
                                           FILE_SHARE_READ, &security, CREATE_ALWAYS,
                                           FILE_ATTRIBUTE_NORMAL, nullptr);
        if (stdin_handle == INVALID_HANDLE_VALUE || stdout_handle == INVALID_HANDLE_VALUE ||
            stderr_handle == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            result.error = "cannot open process redirection files (Windows error " +
                           std::to_string(error) + ")";
            if (stdin_handle != INVALID_HANDLE_VALUE) CloseHandle(stdin_handle);
            if (stdout_handle != INVALID_HANDLE_VALUE) CloseHandle(stdout_handle);
            if (stderr_handle != INVALID_HANDLE_VALUE) CloseHandle(stderr_handle);
            return result;
        }

        STARTUPINFOA startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = stdin_handle;
        startup.hStdOutput = stdout_handle;
        startup.hStdError = stderr_handle;
        std::string command_line = windows_command_line(command);
        created = CreateProcessA(nullptr, command_line.data(), nullptr, nullptr, TRUE,
                                 CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
        if (!created) {
            create_error = GetLastError();
        }
        CloseHandle(stdin_handle);
        CloseHandle(stdout_handle);
        CloseHandle(stderr_handle);
    }
    if (!created) {
        result.error = "cannot start process (Windows error " +
                       std::to_string(create_error) + ")";
        return result;
    }

    result.started = true;
    const double millis = std::max(timeout_seconds * 1000.0, 1.0);
    const DWORD wait_ms = millis >= static_cast<double>(MAXDWORD - 1)
                              ? MAXDWORD - 1
                              : static_cast<DWORD>(millis);
    const DWORD wait_result = WaitForSingleObject(process.hProcess, wait_ms);
    if (wait_result == WAIT_TIMEOUT) {
        result.timed_out = true;
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, INFINITE);
    } else if (wait_result != WAIT_OBJECT_0) {
        result.error = "cannot wait for process (Windows error " +
                       std::to_string(GetLastError()) + ")";
    }

    DWORD exit_code = 1;
    if (GetExitCodeProcess(process.hProcess, &exit_code)) {
        result.exit_code = static_cast<int>(exit_code);
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
#else
    std::vector<char*> argv;
    argv.reserve(command.size() + 1);
    for (const auto& item : command) {
        argv.push_back(const_cast<char*>(item.c_str()));
    }
    argv.push_back(nullptr);
    const pid_t child = fork();
    if (child < 0) {
        result.error = "cannot create process: " + std::string(std::strerror(errno));
        return result;
    }
    if (child == 0) {
        const int in_fd = open(stdin_path.c_str(), O_RDONLY);
        const int out_fd = open(stdout_path.c_str(), O_WRONLY | O_TRUNC);
        const int err_fd = open(stderr_path.c_str(), O_WRONLY | O_TRUNC);
        if (in_fd < 0 || out_fd < 0 || err_fd < 0 ||
            dup2(in_fd, STDIN_FILENO) < 0 || dup2(out_fd, STDOUT_FILENO) < 0 ||
            dup2(err_fd, STDERR_FILENO) < 0) {
            _exit(126);
        }
        close(in_fd);
        close(out_fd);
        close(err_fd);

        if (memory_limit_mb > 0) {
            const rlim_t limit = static_cast<rlim_t>(memory_limit_mb) * 1024 * 1024;
            const struct rlimit memory_limit{limit, limit};
            if (setrlimit(RLIMIT_AS, &memory_limit) != 0) {
                const char message[] = "cannot set memory limit\n";
                write(STDERR_FILENO, message, sizeof(message) - 1);
                _exit(126);
            }
        }

        execvp(argv[0], argv.data());
        const char message[] = "cannot execute child process\n";
        write(STDERR_FILENO, message, sizeof(message) - 1);
        _exit(127);
    }

    result.started = true;
    int status = 0;
    const auto deadline = started_at +
                          std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                              std::chrono::duration<double>(timeout_seconds));
    while (true) {
        const pid_t waited = waitpid(child, &status, WNOHANG);
        if (waited == child) {
            break;
        }
        if (waited < 0 && errno != EINTR) {
            result.error = "cannot wait for process: " + std::string(std::strerror(errno));
            break;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            result.timed_out = true;
            kill(child, SIGKILL);
            while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        result.exit_code = 128 + WTERMSIG(status);
    }
#endif

    result.elapsed_seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - started_at).count();
    result.out = read_text_file(stdout_path);
    result.err = read_text_file(stderr_path);
    return result;
}

}  // namespace stressforge
