#include "../development/src/ToolRequestValidation.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>

int main()
{
    using namespace ue::development::detail;
    namespace fs = std::filesystem;
#if defined(_WIN32)
    const fs::path executable = L"C:\\tool.exe";
    const fs::path directory = L"C:\\work";
#else
    const fs::path executable = "/tool";
    const fs::path directory = "/work";
#endif
    std::vector<std::string> arguments;
    std::vector<SToolEnvironmentEntry> environment;
    const auto valid = [&]
    { return ValidToolInvocationText(executable, directory, arguments, environment); };
    bool ok = true;
    const auto check = [&ok](bool condition, const char* message)
    {
        if (!condition)
            std::cerr << "Failed: " << message << '\n';
        ok &= condition;
    };
    check(valid(), "empty explicit argument and environment lists");
    arguments = {"", "a b", "a\\b", "\xc3\xa9"};
    environment = {{"_PATH", ""}, {"Mixed1", "value"}};
    check(valid(), "empty values and valid UTF-8");
    environment.push_back({"mIXED1", "other"});
    check(!valid(), "case-folded duplicate environment names");
    environment = {{"1NAME", ""}};
    check(!valid(), "invalid initial name character");
    environment = {{"NAME=", ""}};
    check(!valid(), "invalid name separator");
    environment = {{"NAME", std::string("a\0b", 3)}};
    check(!valid(), "embedded NUL in environment value");
    environment.clear();
    arguments = {std::string("a\0b", 3)};
    check(!valid(), "embedded NUL in argument");
    arguments = {"\xc0\x80"};
    check(!valid(), "invalid UTF-8 in argument");
    arguments.assign(MaximumToolEntries, "");
    check(valid(), "maximum argument count");
    arguments.emplace_back();
    check(!valid(), "excess argument count");
    arguments.clear();
    for (std::size_t index = 0; index < MaximumToolEntries; ++index)
        environment.push_back({"V" + std::to_string(index), ""});
    check(valid(), "maximum environment count");
    environment.push_back({"EXTRA", ""});
    check(!valid(), "excess environment count");
    environment.clear();
    const auto paths = executable.u8string().size() + directory.u8string().size() + 2;
    arguments = {std::string(MaximumToolTextBytes - paths - 1, 'a')};
    check(valid(), "exact text budget including separators");
    arguments.front() += 'a';
    check(!valid(), "text budget exceeded");
    arguments.clear();
    check(!ValidToolInvocationText("tool", directory, arguments, environment),
          "relative executable");
    check(!ValidToolInvocationText(executable, "work", arguments, environment),
          "relative directory");
#if defined(_WIN32)
    check(
        !ValidToolInvocationText(L"\\\\server\\share\\tool.exe", directory, arguments, environment),
        "UNC executable refused");
    check(!ValidToolInvocationText(L"C:\\tool.exe:stream", directory, arguments, environment),
          "alternate stream refused");
#endif
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
