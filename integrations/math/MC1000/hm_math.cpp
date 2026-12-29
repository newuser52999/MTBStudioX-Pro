#include "hm_decimal.hpp"
#include <iostream>
#include <sstream>

#if defined(MTB_MSVC_CXX26_PREVIEW)
static_assert(_MSVC_LANG > 202302L, "MSVC preview mode was overridden after configuration");
#endif

using mtb::math::mc1000::hm_aml::Decimal;

static Decimal read_number(std::istream& input) {
    std::string token;
    if (!(input >> token)) throw std::invalid_argument("missing number");
    return Decimal(token);
}

// Read from a stream so a long calculation need not fit a shell command line.
static Decimal calculate(std::istream& input) {
    std::string op;
    input >> op;
    if (op == "sum" || op == "dot") {
        Decimal result;
        do {
            auto term = read_number(input);
            if (op == "dot") term = term * read_number(input);
            result = result + term;
        } while (input >> std::ws && !input.eof());
        return result;
    }
    const auto a = read_number(input);
    const auto b = read_number(input);
    std::string extra;
    if (input >> extra) throw std::invalid_argument("expected two numbers");
    if (op == "add") return a + b;
    if (op == "sub") return a - b;
    if (op == "mul") return a * b;
    throw std::invalid_argument("unknown operation");
}

int main(int argc, char** argv) {
    const bool interactive = argc == 1;
    if (!interactive && (argc != 2 || std::string_view(argv[1]) != "--batch")) {
        std::cerr << "Usage: mtb_hm_math [--batch] < calculations.txt\n";
        return 2;
    }
    if (interactive) {
        std::cout << "MTB High Math | Exact decimals | Enter one calculation per line\n"
                     "add 0.1 0.2   sub 1 .01   mul -3 2.5   sum 1 2 3\n"
                     "dot 2 3 4 5   computes 2*3 + 4*5. Enter quit to close.\n";
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (interactive && line == "quit") return 0;
        try {
            std::istringstream input(line);
            std::cout << calculate(input).str() << '\n';
            if (!std::cout) return 1;
        } catch (const std::exception& e) {
            std::cerr << "High Math: " << e.what() << '\n';
            if (!interactive) return 1;
        }
    }
    return std::cin.eof() && !std::cin.bad() ? 0 : 1;
}
