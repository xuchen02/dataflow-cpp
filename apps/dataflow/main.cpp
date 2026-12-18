// The command-line interface. Real commands (`run`, `generate`) and CLI11 arrive with #17;
// for now it only identifies itself, so the build produces a runnable program.
#include <dataflow/version.hpp>

#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

namespace
{

constexpr std::string_view usage = R"(Usage: dataflow [--help | --version]

A C++20 data processing engine for CSV and JSON Lines.
Commands are not implemented yet; see https://github.com/xuchen02/dataflow-cpp.

Options:
  -h, --help     Show this help and exit
  --version      Show the version and exit
)";

// Exit code for a command line that cannot be understood, as most command-line tools use.
constexpr int exit_usage_error = 2;

} // namespace

int main(int argc, char* argv[])
{
    const std::span<char*> args(argv, static_cast<std::size_t>(argc));

    if (args.size() == 2 && std::string_view(args[1]) == "--version")
    {
        std::cout << "dataflow " << dataflow::version() << '\n';
        return EXIT_SUCCESS;
    }
    if (args.size() == 2 && (std::string_view(args[1]) == "--help" || std::string_view(args[1]) == "-h"))
    {
        std::cout << usage;
        return EXIT_SUCCESS;
    }

    std::cerr << usage;
    return exit_usage_error;
}
