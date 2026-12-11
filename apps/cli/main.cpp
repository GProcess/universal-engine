#include <universal/version.hpp>

#include <iostream>
#include <string_view>

int main(int argc, char* argv[]) {
    if (argc == 1 || (argc == 2 && std::string_view{argv[1]} == "--help")) {
        std::cout << "Usage: universal [--help | --version]\n";
        return 0;
    }
    if (argc == 2 && std::string_view{argv[1]} == "--version") {
        std::cout << "Universal Engine " << universal::version() << '\n';
        return 0;
    }
    std::cerr << "Invalid arguments. Use --help.\n";
    return 2;
}
