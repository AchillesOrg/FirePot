#include "bytecode.hpp"
#include "compiler.hpp"
#include "error.hpp"
#include "explain.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "vm.hpp"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_passed = 0;
int g_failed = 0;

void check(bool cond, const std::string& name, const std::string& detail = "") {
    if (cond) {
        ++g_passed;
    } else {
        ++g_failed;
        std::cerr << "[FAIL] " << name;
        if (!detail.empty()) std::cerr << " — " << detail;
        std::cerr << "\n";
    }
}

std::string run_capture(const std::string& src) {
    std::ostringstream oss;
    firepot::VM vm(oss);
    vm.eval_source(src, false);
    return oss.str();
}

firepot::Value eval_expr(const std::string& src) {
    std::ostringstream oss;
    firepot::VM vm(oss);
    return vm.eval_source(src, true);
}

bool expect_error(const std::string& src, const std::string& expected_substr) {
    try {
        std::ostringstream oss;
        firepot::VM vm(oss);
        vm.eval_source(src, false);
        return false;
    } catch (const firepot::FirePotError& e) {
        return std::string(e.what()).find(expected_substr) != std::string::npos;
    }
}

std::string read_file_str(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

void test_lexer() {
    firepot::Lexer lx(R"(
        // line comment
        /* block comment */
        const MASK = 0xFF_00
        var bits = 0b1010_0101
        var pi = 3.14
        var msg = "hi\n\"kiln\"\x41"
        for i in 0..10 { }
        for j in 0..=5 { }
    )");
    auto toks = lx.tokenize();
    check(toks.size() > 20, "lexer: token count");
    check(toks[0].kind == firepot::TokenKind::KwConst, "lexer: const keyword");
    check(toks[3].kind == firepot::TokenKind::Int && toks[3].int_val == 0xFF00, "lexer: hex literal with underscore");
    check(toks[7].kind == firepot::TokenKind::Int && toks[7].int_val == 0xA5, "lexer: binary literal");
    check(toks[11].kind == firepot::TokenKind::Float && toks[11].float_val == 3.14, "lexer: float literal");
    check(toks[15].kind == firepot::TokenKind::String && toks[15].lexeme == "hi\n\"kiln\"A", "lexer: string escapes");

    bool found_dotdot = false;
    bool found_dotdoteq = false;
    for (const auto& t : toks) {
        if (t.kind == firepot::TokenKind::DotDot) found_dotdot = true;
        if (t.kind == firepot::TokenKind::DotDotEq) found_dotdoteq = true;
    }
    check(found_dotdot && found_dotdoteq, "lexer: range tokens .. and ..=");
    check(expect_error("var x = 0x", "invalid hex"), "lexer: invalid hex literal error");
    check(expect_error("var s = \"unterminated", "unterminated string"), "lexer: unterminated string error");
}

void test_parser_and_precedence() {
    auto v1 = eval_expr("2 + 3 * 4");
    check(v1.kind == firepot::ValueKind::Int && v1.int_val == 14, "parser: arithmetic precedence");

    auto v2 = eval_expr("(2 + 3) * 4");
    check(v2.kind == firepot::ValueKind::Int && v2.int_val == 20, "parser: grouping parentheses");

    auto v3 = eval_expr("1 << 4 | 0x03 & 0x01");
    check(v3.kind == firepot::ValueKind::Int && v3.int_val == 17, "parser: shift/bitwise precedence");

    check(expect_error("var = 5", "expected variable name"), "parser: invalid var syntax");
    check(expect_error("const X", "must have an initializer"), "parser: const without initializer");
}

void test_bitwise_and_hex() {
    std::string out = run_capture(R"(
        var r = 0x0F
        r |= 0xF0
        println(hex(r))
        r &= 0x5A
        println(hex(r))
        r ^= 0xFF
        println(hex(r))
        var s = (1 << 8) >> 2
        println(s)
        var b = byte(0x05)
        println(typeof(b), hex(b), bin(b), hex(~b))
    )");
    check(out == "0xFF\n0x5A\n0xA5\n64\nbyte 0x05 0b00000101 0xFA\n",
          "vm: bitwise, shifts, hex, bin, byte", "got: " + out);
}

void test_const_and_scoping() {
    check(expect_error("const MAX = 10\nMAX = 20", "cannot reassign const"), "vm: global const immutability");
    check(expect_error("proc f() { const X = 1\n X = 2 }", "cannot reassign const"), "compiler: local const immutability");

    std::string out = run_capture(R"(
        var x = 1
        {
            var x = 2
            println(x)
        }
        println(x)
    )");
    check(out == "2\n1\n", "vm: lexical block shadowing", "got: " + out);
}

void test_records() {
    std::string out = run_capture(R"(
        record Service { name, port, active }
        var s1 = Service { name: "kilnd", port: 8080, active: true }
        var s2 = Service("netd", 9000, false)
        s2.active = true
        s1.port += 1
        println(s1.name, s1.port, s1.active)
        println(s2.name, s2.port, s2.active)
        println(typeof(s1), len(s1))
    )");
    check(out == "kilnd 8081 true\nnetd 9000 true\nService 3\n", "vm: records named/positional/mutation", "got: " + out);
    check(expect_error("record A { x }\nvar a = A { y: 1 }", "unknown field"), "vm: record unknown field error");
}

void test_lists_and_loops() {
    std::string out = run_capture(R"(
        var xs = [10, 20, 30]
        push(xs, 40)
        xs[1] += 5
        var sum = 0
        for x in xs {
            sum += x
        }
        println(len(xs), sum)

        var rsum = 0
        for i in 0..10 {
            if i % 2 == 0 { continue }
            if i > 7 { break }
            rsum += i
        }
        println(rsum)

        var inc = 0
        for j in 1..=5 {
            inc += j
        }
        println(inc)

        var w = 0
        while w < 5 {
            w += 1
            if w == 3 { break }
        }
        println(w)
    )");
    check(out == "4 105\n16\n15\n3\n", "vm: lists, for-in, for-range, while, break/continue", "got: " + out);
}

void test_procs_and_recursion() {
    std::string out = run_capture(R"(
        proc fib(n) {
            if n <= 1 { return n }
            return fib(n - 1) + fib(n - 2)
        }
        proc fact(n) {
            if n <= 1 { return 1 }
            return n * fact(n - 1)
        }
        println(fib(10), fact(7))
    )");
    check(out == "55 5040\n", "vm: recursive procs (fib & fact)", "got: " + out);
    check(expect_error("proc f(a, b) { return a + b }\nf(1)", "expects 2 argument"), "vm: proc arity check");
}

void test_stdlib_os_builtins() {
    const std::string tmp_path = "build/firepot_test_io.tmp";
    std::string src =
        "write_file(\"" + tmp_path + "\", \"kiln-ok\")\n"
        "var content = read_file(\"" + tmp_path + "\")\n"
        "assert(content == \"kiln-ok\", \"file roundtrip\")\n"
        "var t0 = clock_ms()\n"
        "assert(t0 >= 0, \"clock non-negative\")\n"
        "var missing = env(\"FIREPOT_NONEXISTENT_VAR_999\", \"fallback\")\n"
        "assert(missing == \"fallback\", \"env default\")\n"
        "println(content, missing)\n";
    std::string out = run_capture(src);
    std::remove(tmp_path.c_str());
    check(out == "kiln-ok fallback\n", "stdlib: write_file, read_file, clock_ms, env, assert", "got: " + out);
    check(expect_error("assert(false, \"boom\")", "boom"), "stdlib: assert failure");
}

void test_disassembler() {
    std::string src = R"(
        proc add(a, b) {
            return a + b
        }
        var res = add(3, 4)
    )";
    firepot::Lexer lx(src);
    firepot::Parser ps(lx.tokenize());
    firepot::Compiler cp;
    auto prog = cp.compile(ps.parse(), false);
    std::string dis = firepot::disassemble_program(prog);
    check(dis.find("== <main> ==") != std::string::npos, "disasm: contains <main> header");
    check(dis.find("== proc add(a, b) ==") != std::string::npos, "disasm: contains proc header");
    check(dis.find("OP_ADD") != std::string::npos, "disasm: contains OP_ADD");
    check(dis.find("OP_CALL") != std::string::npos, "disasm: contains OP_CALL");
    check(dis.find("OP_RETURN") != std::string::npos, "disasm: contains OP_RETURN");
}

void test_explain_mode() {
    std::string src = R"(
        const FLAG = 0x04
        record Service { name, port }
        proc boot(s) {
            return s.port
        }
        var svc = Service { name: "kiln", port: 80 }
        println(boot(svc) | FLAG)
    )";
    std::string exp = firepot::explain_source(src, "test.fp");
    check(exp.find("=== FirePot Explain Mode: test.fp ===") != std::string::npos, "explain: header");
    check(exp.find("immutable const 'FLAG'") != std::string::npos, "explain: const explanation");
    check(exp.find("Defines record schema 'Service'") != std::string::npos, "explain: record explanation");
    check(exp.find("Defines procedure 'boot'") != std::string::npos, "explain: proc explanation");
    check(exp.find("bytecode:") != std::string::npos && exp.find("stack:") != std::string::npos,
          "explain: bytecode and stack metrics");
}

void test_examples() {
    std::vector<std::string> files = {
        "examples/hello.fp",
        "examples/bitwise_registers.fp",
        "examples/kiln_service.fp",
        "examples/calculator.fp"
    };
    for (const auto& path : files) {
        std::string src = read_file_str(path);
        check(!src.empty(), "example exists: " + path);
        std::string out = run_capture(src);
        check(!out.empty(), "example runs with output: " + path);
        std::string exp = firepot::explain_source(src, path);
        check(exp.find("=== FirePot Explain Mode:") != std::string::npos, "example explain works: " + path);
    }
    // Verify specific outputs from calculator.fp
    std::string calc_out = run_capture(read_file_str("examples/calculator.fp"));
    check(calc_out.find("2^10 = 1024") != std::string::npos &&
          calc_out.find("6! = 720") != std::string::npos &&
          calc_out.find("Calculator verified (8 operations).") != std::string::npos,
          "example: calculator.fp expected output");
}

} // namespace

int main() {
    test_lexer();
    test_parser_and_precedence();
    test_bitwise_and_hex();
    test_const_and_scoping();
    test_records();
    test_lists_and_loops();
    test_procs_and_recursion();
    test_stdlib_os_builtins();
    test_disassembler();
    test_explain_mode();
    test_examples();

    std::cout << "FirePot tests: " << g_passed << " passed, " << g_failed << " failed.\n";
    return g_failed == 0 ? 0 : 1;
}
