#include "bytecode.hpp"
#include "compiler.hpp"
#include "error.hpp"
#include "explain.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "repl.hpp"
#include "version.hpp"
#include "vm.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

void print_usage() {
    std::cout << "FirePot " << firepot::VERSION << " — Systems & Scripting Language for Kiln OS\n\n"
              << "Usage:\n"
              << "  firepot run <file.fp>         Compile and execute a FirePot script on the VM\n"
              << "  firepot disasm <file.fp>      Print human-readable bytecode disassembly\n"
              << "  firepot explain <file.fp>     Run Achilles Explain Mode (line-by-line analysis)\n"
              << "  firepot <file.fp> --explain   Run Achilles Explain Mode on a file\n"
              << "  firepot <file.fp>             Shorthand for 'firepot run <file.fp>'\n"
              << "  firepot repl                  Start interactive REPL\n"
              << "  firepot --version | -v        Show version\n"
              << "  firepot --help | -h           Show this help\n";
}

bool read_source_file(const std::string& path, std::string& out) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) {
        std::cerr << "firepot: cannot open file '" << path << "'\n";
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    out = oss.str();
    return true;
}

int cmd_run(const std::string& path) {
    std::string src;
    if (!read_source_file(path, src)) return 1;
    try {
        firepot::VM vm(std::cout);
        vm.eval_source(src, false);
        return 0;
    } catch (const firepot::FirePotError& e) {
        std::cerr << path << ": " << e.what() << "\n";
        return 1;
    }
}

int cmd_disasm(const std::string& path) {
    std::string src;
    if (!read_source_file(path, src)) return 1;
    try {
        firepot::Lexer lexer(src);
        auto tokens = lexer.tokenize();
        firepot::Parser parser(std::move(tokens));
        auto ast = parser.parse();
        firepot::Compiler compiler;
        auto prog = compiler.compile(ast, false);
        std::cout << firepot::disassemble_program(prog);
        return 0;
    } catch (const firepot::FirePotError& e) {
        std::cerr << path << ": " << e.what() << "\n";
        return 1;
    }
}

int cmd_explain(const std::string& path) {
    std::string src;
    if (!read_source_file(path, src)) return 1;
    try {
        std::cout << firepot::explain_source(src, path);
        return 0;
    } catch (const firepot::FirePotError& e) {
        std::cerr << path << ": " << e.what() << "\n";
        return 1;
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        return firepot::run_repl();
    }

    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }

    const std::string& first = args[0];
    if (first == "--help" || first == "-h") {
        print_usage();
        return 0;
    }
    if (first == "--version" || first == "-v") {
        std::cout << "firepot " << firepot::VERSION << "\n";
        return 0;
    }
    if (first == "repl") {
        return firepot::run_repl();
    }
    if (first == "run") {
        if (args.size() < 2) {
            std::cerr << "firepot: 'run' requires a <file.fp> argument\n";
            return 1;
        }
        return cmd_run(args[1]);
    }
    if (first == "disasm") {
        if (args.size() < 2) {
            std::cerr << "firepot: 'disasm' requires a <file.fp> argument\n";
            return 1;
        }
        return cmd_disasm(args[1]);
    }
    if (first == "explain") {
        if (args.size() < 2) {
            std::cerr << "firepot: 'explain' requires a <file.fp> argument\n";
            return 1;
        }
        return cmd_explain(args[1]);
    }

    // Handle `firepot <file.fp> --explain` or `firepot <file.fp> --disasm` or `firepot <file.fp>`
    if (args.size() >= 2 && args[1] == "--explain") {
        return cmd_explain(first);
    }
    if (args.size() >= 2 && args[1] == "--disasm") {
        return cmd_disasm(first);
    }
    if (args.size() == 1 && first[0] != '-') {
        return cmd_run(first);
    }

    std::cerr << "firepot: unknown command or arguments\n";
    print_usage();
    return 1;
}
