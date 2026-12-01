// u01_compare: check two U01 bunkering plans side by side and print JSON.
//
//   u01_compare 20,40 19,41
//   u01_compare 20,40 19,41 --output result.json
//
// Exit codes: 0 both inputs valid (each plan may still pass or fail),
//             2 at least one plan has invalid input, 64 usage error,
//             74 output could not be written (file close or stdout write/flush failed).
#include <csignal>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "u01_compare.hpp"

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#endif

static void usage(std::ostream& o) {
    o << "usage: u01_compare <plan1 A,B> <plan2 A,B> [--output FILE]\n"
         "  purchase quantities in tonnes at A and B, up to 3 decimals, 0..100\n"
         "  example: u01_compare 20,40 19,41\n";
}

int main(int argc, char** argv) {
    std::vector<std::string> plans;
    std::string output;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            usage(std::cout);
            return 0;
        } else if (arg == "--output") {
            if (i + 1 >= argc) {
                usage(std::cerr);
                return 64;
            }
            output = argv[++i];
        } else {
            plans.push_back(arg);
        }
    }
    if (plans.size() != 2) {
        std::cerr << "error: exactly two plans are required\n";
        usage(std::cerr);
        return 64;
    }

    std::vector<u01::PlanResult> results{u01::check_plan("plan1", plans[0]), u01::check_plan("plan2", plans[1])};
    const std::string json = u01::to_json(results);
    const bool all_valid = results[0].valid_input() && results[1].valid_input();

    if (!output.empty()) {
        std::ofstream f(output, std::ios::binary);
        f << json;
        f.close();  // flush errors (e.g. disk full) surface here, not in operator<<
        if (!f) {
            std::cerr << "error: cannot write " << output << "\n";
            return 74;
        }
    } else {
#ifdef _WIN32
        SetConsoleOutputCP(CP_UTF8);
        _setmode(_fileno(stdout), _O_BINARY);  // keep "\n" so output bytes match on every OS
#elif defined(SIGPIPE)
        // A closed pipe should reach the write/flush check, not terminate the CLI.
        std::signal(SIGPIPE, SIG_IGN);
#endif
        const std::size_t written = std::fwrite(json.data(), 1, json.size(), stdout);
        if (written != json.size() || std::fflush(stdout) != 0) {
            std::cerr << "error: cannot write JSON to stdout\n";
            return 74;
        }
    }
    return all_valid ? 0 : 2;
}
