#include "ToolProcess.hpp"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#endif
#endif

#include "PathText.hpp"

namespace haylen::shaderc {

#ifdef _WIN32

bool ToolProcess::run(const std::vector<std::string>& arguments, const std::filesystem::path& log) {
    // The log is the only handle that the tool inherits, so the tools that other threads start at the same time never hold the logs of each other.
    SECURITY_ATTRIBUTES inheritable{.nLength = sizeof(SECURITY_ATTRIBUTES), .lpSecurityDescriptor = nullptr, .bInheritHandle = TRUE};
    const HANDLE output = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inheritable, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output == INVALID_HANDLE_VALUE) {
        throw std::runtime_error(std::format("The log \"{}\" of a tool cannot be written.", PathText::of(log)));
    }

    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<std::byte> storage(size);
    const auto attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    HANDLE inherited = output;
    const bool prepared = InitializeProcThreadAttributeList(attributes, 1, 0, &size) && UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &inherited, sizeof(HANDLE), nullptr, nullptr);

    std::wstring command;
    for (const std::string& argument : arguments) {
        command += quote(argument) + L" ";
    }
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(STARTUPINFOEXW);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = nullptr;
    startup.StartupInfo.hStdOutput = output;
    startup.StartupInfo.hStdError = output;
    startup.lpAttributeList = attributes;
    PROCESS_INFORMATION process{};
    const bool started = prepared && CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW, nullptr, nullptr, &startup.StartupInfo, &process);
    const DWORD failure = started ? 0 : GetLastError();
    if (prepared) {
        DeleteProcThreadAttributeList(attributes);
    }

    if (!started) {
        const std::string reason = std::format("The tool \"{}\" cannot start, and Windows reports the error {}.", arguments.front(), failure);
        DWORD written = 0;
        WriteFile(output, reason.data(), static_cast<DWORD>(reason.size()), &written, nullptr);
        CloseHandle(output);
        return false;
    }

    CloseHandle(output);
    CloseHandle(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD status = 1;
    const bool read = GetExitCodeProcess(process.hProcess, &status);
    CloseHandle(process.hProcess);
    return read && status == 0;
}

std::wstring ToolProcess::widen(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (size <= 0) {
        throw std::runtime_error(std::format("The argument \"{}\" of a tool is no UTF-8 text.", text));
    }
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), wide.data(), size);
    return wide;
}

// The quotes follow the rules by which programs of Windows split their command line, which double the backslashes in front of a quote and escape the quote.
std::wstring ToolProcess::quote(std::string_view argument) {
    const std::wstring wide = widen(argument);
    std::wstring quoted = L"\"";
    std::size_t backslashes = 0;
    for (const wchar_t character : wide) {
        if (character == L'\\') {
            ++backslashes;
            continue;
        }
        if (character == L'"') {
            quoted.append(backslashes * 2 + 1, L'\\');
        } else {
            quoted.append(backslashes, L'\\');
        }
        backslashes = 0;
        quoted += character;
    }
    quoted.append(backslashes * 2, L'\\');
    return quoted + L"\"";
}

#else

bool ToolProcess::run(const std::vector<std::string>& arguments, const std::filesystem::path& log) {
    // The child opens the log as its output and errors, so the tools that other threads start at the same time never hold the logs of each other.
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO);

    std::vector<char*> argv;
    std::vector<std::string> copies(arguments);
    for (std::string& argument : copies) {
        argv.push_back(argument.data());
    }
    argv.push_back(nullptr);
#ifdef __APPLE__
    char** const environment = *_NSGetEnviron();
#else
    char** const environment = environ;
#endif

    pid_t child = 0;
    const int failure = posix_spawnp(&child, argv.front(), &actions, nullptr, argv.data(), environment);
    posix_spawn_file_actions_destroy(&actions);
    if (failure != 0) {
        writeFile(log, std::format("The tool \"{}\" cannot start: {}.", arguments.front(), std::strerror(failure)));
        return false;
    }

    int status = 0;
    while (waitpid(child, &status, 0) == -1) {
        if (errno != EINTR) {
            throw std::runtime_error(std::format("The tool \"{}\" started, and its end cannot be read: {}.", arguments.front(), std::strerror(errno)));
        }
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

#endif

void ToolProcess::writeFile(const std::filesystem::path& path, std::string_view bytes) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!stream) {
        throw std::runtime_error(std::format("The file \"{}\" cannot be written for a tool.", PathText::of(path)));
    }
}

std::string ToolProcess::readFile(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

std::string ToolProcess::readLog(const std::filesystem::path& path) {
    std::string text = readFile(path);
    std::ranges::replace(text, '\n', ' ');
    std::ranges::replace(text, '\r', ' ');
    while (!text.empty() && text.back() == ' ') {
        text.pop_back();
    }
    return text;
}

} // namespace haylen::shaderc
