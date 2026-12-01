#include "repl.hpp"
#include "bytecode.hpp"
#include "compiler.hpp"
#include "error.hpp"
#include "explain.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "version.hpp"
#include "vm.hpp"

#include <iostream>
#include <string>

namespace firepot {

namespace {

int brace_balance(const std::string& s) {
    int depth = 0;
    bool in_str = false;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (in_str) {
            if (c == '\\' && i + 1 < s.size()) {
                ++i;
            } else if (c == '"') {
                in_str = false;
            }
            continue;
        }
        if (c == '"') in_str = true;
        else if (c == '/' && i + 1 < s.size() && s[i + 1] == '/') break;
        else if (c == '{') ++depth;
        else if (c == '}') --depth;
    }
    return depth;
}

} // namespace

int run_repl() {
    VM vm(std::cout);
    std::cout << "FirePot " << VERSION << " (Kiln OS Bytecode VM)\n";
    std::cout << "Type expressions or statements. Commands: :help, :disasm <code...>, :explain <code...>, :quit\n";

    std::string buffer;
    std::string line;
    while (true) {
        std::cout << (buffer.empty() ? "fp> " : "..> ") << std::flush;
        if (!std::getline(std::cin, line)) {
            std::cout << "\n";
            break;
        }

        if (buffer.empty()) {
            if (line == ":quit" || line == ":exit" || line == "exit" || line == "quit") {
                break;
            }
            if (line == ":help") {
                std::cout << "  :disasm <code>   Show bytecode disassembly for snippet\n"
                          << "  :explain <code>  Show Achilles Explain Mode for snippet\n"
                          << "  :quit            Exit REPL\n";
                continue;
            }
            if (line.rfind(":disasm ", 0) == 0) {
                std::string snippet = line.substr(8);
                try {
                    Lexer lx(snippet);
                    Parser ps(lx.tokenize());
                    Compiler cp;
                    auto prog = cp.compile(ps.parse(), true);
                    std::cout << disassemble_program(prog);
                } catch (const FirePotError& e) {
                    std::cerr << e.what() << "\n";
                }
                continue;
            }
            if (line.rfind(":explain ", 0) == 0) {
                std::string snippet = line.substr(9);
                try {
                    std::cout << explain_source(snippet, "<repl>");
                } catch (const FirePotError& e) {
                    std::cerr << e.what() << "\n";
                }
                continue;
            }
            if (line.empty()) continue;
        }

        buffer += line + "\n";
        if (brace_balance(buffer) > 0) {
            continue;
        }

        try {
            Value res = vm.eval_source(buffer, true);
            if (res.kind != ValueKind::Nil) {
                std::cout << res.to_repr() << "\n";
            }
        } catch (const FirePotError& e) {
            std::cerr << e.what() << "\n";
        }
        buffer.clear();
    }
    return 0;
}

} // namespace firepot
