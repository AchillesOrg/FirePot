#include "vm.hpp"
#include "compiler.hpp"
#include "error.hpp"
#include "lexer.hpp"
#include "parser.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace firepot {

namespace {

constexpr size_t MAX_CALL_DEPTH = 1024;

std::string format_hex(const Value& v, int line) {
    if (!v.is_integer_like()) {
        throw FirePotError("runtime", line, 0, "hex() expects an int or byte");
    }
    std::ostringstream oss;
    if (v.kind == ValueKind::Byte) {
        oss << "0x" << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
            << static_cast<unsigned>(v.byte_val);
    } else {
        uint64_t uv = static_cast<uint64_t>(v.int_val);
        oss << "0x" << std::uppercase << std::hex << uv;
    }
    return oss.str();
}

std::string format_bin(const Value& v, int line) {
    if (!v.is_integer_like()) {
        throw FirePotError("runtime", line, 0, "bin() expects an int or byte");
    }
    if (v.kind == ValueKind::Byte) {
        std::string out = "0b";
        for (int i = 7; i >= 0; --i) {
            out.push_back(((v.byte_val >> i) & 1) ? '1' : '0');
        }
        return out;
    }
    uint64_t uv = static_cast<uint64_t>(v.int_val);
    if (uv == 0) return "0b0";
    std::string bits;
    while (uv > 0) {
        bits.push_back((uv & 1) ? '1' : '0');
        uv >>= 1;
    }
    std::string out = "0b";
    for (auto it = bits.rbegin(); it != bits.rend(); ++it) {
        out.push_back(*it);
    }
    return out;
}

} // namespace

VM::VM(std::ostream& out) : out_(out) {
    register_builtins();
}

void VM::register_builtins() {
    auto def = [&](const std::string& name, NativeFn fn) {
        globals_[name] = GlobalEntry{Value::make_native(name, std::move(fn)), true};
    };

    def("print", [](VM& vm, const std::vector<Value>& args, int) -> Value {
        for (size_t i = 0; i < args.size(); ++i) {
            if (i > 0) vm.output() << " ";
            vm.output() << args[i].to_string();
        }
        return Value::nil();
    });

    def("println", [](VM& vm, const std::vector<Value>& args, int) -> Value {
        for (size_t i = 0; i < args.size(); ++i) {
            if (i > 0) vm.output() << " ";
            vm.output() << args[i].to_string();
        }
        vm.output() << "\n";
        return Value::nil();
    });

    def("hex", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (args.size() != 1) {
            throw FirePotError("runtime", line, 0, "hex() expects 1 argument");
        }
        return Value::make_string(format_hex(args[0], line));
    });

    def("bin", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (args.size() != 1) {
            throw FirePotError("runtime", line, 0, "bin() expects 1 argument");
        }
        return Value::make_string(format_bin(args[0], line));
    });

    def("len", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (args.size() != 1) {
            throw FirePotError("runtime", line, 0, "len() expects 1 argument");
        }
        const auto& v = args[0];
        if (v.kind == ValueKind::String) {
            return Value::make_int(static_cast<int64_t>(v.str_val.size()));
        }
        if (v.kind == ValueKind::List && v.list_val) {
            return Value::make_int(static_cast<int64_t>(v.list_val->items.size()));
        }
        if (v.kind == ValueKind::Record && v.record_val) {
            return Value::make_int(static_cast<int64_t>(v.record_val->type->fields.size()));
        }
        throw FirePotError("runtime", line, 0, "len() not supported for type '" + v.type_name() + "'");
    });

    def("push", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (args.size() != 2) {
            throw FirePotError("runtime", line, 0, "push() expects 2 arguments (list, value)");
        }
        if (args[0].kind != ValueKind::List || !args[0].list_val) {
            throw FirePotError("runtime", line, 0, "push() first argument must be a list");
        }
        args[0].list_val->items.push_back(args[1]);
        return Value::make_int(static_cast<int64_t>(args[0].list_val->items.size()));
    });

    def("env", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (args.empty() || args.size() > 2) {
            throw FirePotError("runtime", line, 0, "env() expects 1 or 2 arguments (name, default?)");
        }
        if (args[0].kind != ValueKind::String) {
            throw FirePotError("runtime", line, 0, "env() name must be a string");
        }
        const char* val = std::getenv(args[0].str_val.c_str());
        if (val != nullptr) {
            return Value::make_string(val);
        }
        return args.size() == 2 ? args[1] : Value::nil();
    });

    def("clock_ms", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (!args.empty()) {
            throw FirePotError("runtime", line, 0, "clock_ms() expects 0 arguments");
        }
        auto now = std::chrono::steady_clock::now().time_since_epoch();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
        return Value::make_int(static_cast<int64_t>(ms));
    });

    def("read_file", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (args.size() != 1 || args[0].kind != ValueKind::String) {
            throw FirePotError("runtime", line, 0, "read_file() expects 1 string path");
        }
        std::ifstream ifs(args[0].str_val, std::ios::binary);
        if (!ifs) {
            throw FirePotError("runtime", line, 0, "read_file(): cannot open '" + args[0].str_val + "'");
        }
        std::ostringstream oss;
        oss << ifs.rdbuf();
        return Value::make_string(oss.str());
    });

    def("write_file", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (args.size() != 2 || args[0].kind != ValueKind::String || args[1].kind != ValueKind::String) {
            throw FirePotError("runtime", line, 0, "write_file() expects 2 string arguments (path, content)");
        }
        std::ofstream ofs(args[0].str_val, std::ios::binary);
        if (!ofs) {
            throw FirePotError("runtime", line, 0, "write_file(): cannot write '" + args[0].str_val + "'");
        }
        ofs << args[1].str_val;
        if (!ofs) {
            throw FirePotError("runtime", line, 0, "write_file(): I/O error writing '" + args[0].str_val + "'");
        }
        return Value::make_bool(true);
    });

    def("assert", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (args.empty() || args.size() > 2) {
            throw FirePotError("runtime", line, 0, "assert() expects 1 or 2 arguments (cond, msg?)");
        }
        if (!args[0].is_truthy()) {
            std::string msg = args.size() == 2 ? args[1].to_string() : "assertion failed";
            throw FirePotError("runtime", line, 0, "assertion failed: " + msg);
        }
        return Value::make_bool(true);
    });

    def("byte", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (args.size() != 1 || !args[0].is_number()) {
            throw FirePotError("runtime", line, 0, "byte() expects 1 numeric argument");
        }
        return Value::make_byte(static_cast<uint8_t>(args[0].as_int64() & 0xFF));
    });

    def("int", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (args.size() != 1) {
            throw FirePotError("runtime", line, 0, "int() expects 1 argument");
        }
        if (args[0].is_number()) return Value::make_int(args[0].as_int64());
        if (args[0].kind == ValueKind::Bool) return Value::make_int(args[0].bool_val ? 1 : 0);
        if (args[0].kind == ValueKind::String) {
            try {
                return Value::make_int(std::stoll(args[0].str_val, nullptr, 0));
            } catch (...) {
                throw FirePotError("runtime", line, 0, "int(): cannot parse '" + args[0].str_val + "'");
            }
        }
        throw FirePotError("runtime", line, 0, "int() cannot convert type '" + args[0].type_name() + "'");
    });

    def("float", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (args.size() != 1) {
            throw FirePotError("runtime", line, 0, "float() expects 1 argument");
        }
        if (args[0].is_number()) return Value::make_float(args[0].as_double());
        if (args[0].kind == ValueKind::String) {
            try {
                return Value::make_float(std::stod(args[0].str_val));
            } catch (...) {
                throw FirePotError("runtime", line, 0, "float(): cannot parse '" + args[0].str_val + "'");
            }
        }
        throw FirePotError("runtime", line, 0, "float() cannot convert type '" + args[0].type_name() + "'");
    });

    def("str", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (args.size() != 1) {
            throw FirePotError("runtime", line, 0, "str() expects 1 argument");
        }
        return Value::make_string(args[0].to_string());
    });

    def("typeof", [](VM&, const std::vector<Value>& args, int line) -> Value {
        if (args.size() != 1) {
            throw FirePotError("runtime", line, 0, "typeof() expects 1 argument");
        }
        return Value::make_string(args[0].type_name());
    });
}

Value VM::pop(int line) {
    if (stack_.empty()) {
        throw FirePotError("runtime", line, 0, "VM stack underflow");
    }
    Value v = std::move(stack_.back());
    stack_.pop_back();
    return v;
}

const Value& VM::peek(size_t distance, int line) const {
    if (distance >= stack_.size()) {
        throw FirePotError("runtime", line, 0, "VM stack underflow");
    }
    return stack_[stack_.size() - 1 - distance];
}

void VM::call_value(const Value& callee, uint8_t argc, int line) {
    if (callee.kind == ValueKind::Proc && callee.proc_val) {
        const auto& proc = callee.proc_val;
        if (argc != proc->params.size()) {
            throw FirePotError("runtime", line, 0,
                               "proc '" + proc->name + "' expects " + std::to_string(proc->params.size()) +
                               " argument(s), got " + std::to_string(argc));
        }
        if (frames_.size() >= MAX_CALL_DEPTH) {
            throw FirePotError("runtime", line, 0, "stack overflow (max call depth exceeded)");
        }
        CallFrame frame;
        frame.proc = proc;
        frame.ip = 0;
        frame.base_slot = stack_.size() - argc - 1;
        frames_.push_back(std::move(frame));
        return;
    }

    if (callee.kind == ValueKind::Native && callee.native_val) {
        std::vector<Value> args(argc);
        for (int i = static_cast<int>(argc) - 1; i >= 0; --i) {
            args[static_cast<size_t>(i)] = pop(line);
        }
        pop(line); // pop callee
        Value res = callee.native_val->fn(*this, args, line);
        stack_.push_back(std::move(res));
        return;
    }

    if (callee.kind == ValueKind::RecordType && callee.record_type_val) {
        const auto& rt = callee.record_type_val;
        if (argc != rt->fields.size()) {
            throw FirePotError("runtime", line, 0,
                               "record '" + rt->name + "' expects " + std::to_string(rt->fields.size()) +
                               " positional argument(s), got " + std::to_string(argc));
        }
        std::vector<Value> args(argc);
        for (int i = static_cast<int>(argc) - 1; i >= 0; --i) {
            args[static_cast<size_t>(i)] = pop(line);
        }
        pop(line); // pop RecordType
        auto rec = std::make_shared<RecordObj>();
        rec->type = rt;
        for (size_t i = 0; i < rt->fields.size(); ++i) {
            rec->fields[rt->fields[i]] = std::move(args[i]);
        }
        stack_.push_back(Value::make_record(std::move(rec)));
        return;
    }

    throw FirePotError("runtime", line, 0, "value of type '" + callee.type_name() + "' is not callable");
}

Value VM::eval_source(const std::string& source, bool repl_mode) {
    Lexer lexer(source);
    auto tokens = lexer.tokenize();
    Parser parser(std::move(tokens));
    auto ast = parser.parse();
    Compiler compiler;
    auto compiled = compiler.compile(ast, repl_mode);
    return run(compiled);
}

Value VM::run(const CompiledProgram& program) {
    stack_.clear();
    frames_.clear();

    stack_.push_back(Value::make_proc(program.main_proc));
    frames_.push_back(CallFrame{program.main_proc, 0, 0});

    while (!frames_.empty()) {
        auto& frame = frames_.back();
        const Chunk& ch = frame.proc->chunk;
        if (frame.ip >= ch.code.size()) {
            frames_.pop_back();
            continue;
        }
        int line = ch.lines[frame.ip];
        OpCode op = static_cast<OpCode>(ch.code[frame.ip++]);

        switch (op) {
            case OpCode::OP_CONST: {
                uint16_t idx = ch.read_u16(frame.ip);
                frame.ip += 2;
                stack_.push_back(ch.constants[idx]);
                break;
            }
            case OpCode::OP_NIL:
                stack_.push_back(Value::nil());
                break;
            case OpCode::OP_TRUE:
                stack_.push_back(Value::make_bool(true));
                break;
            case OpCode::OP_FALSE:
                stack_.push_back(Value::make_bool(false));
                break;
            case OpCode::OP_POP:
                pop(line);
                break;
            case OpCode::OP_DUP:
                stack_.push_back(peek(0, line));
                break;
            case OpCode::OP_GET_LOCAL: {
                uint16_t slot = ch.read_u16(frame.ip);
                frame.ip += 2;
                stack_.push_back(stack_[frame.base_slot + slot]);
                break;
            }
            case OpCode::OP_SET_LOCAL: {
                uint16_t slot = ch.read_u16(frame.ip);
                frame.ip += 2;
                stack_[frame.base_slot + slot] = peek(0, line);
                break;
            }
            case OpCode::OP_DEF_GLOBAL: {
                uint16_t idx = ch.read_u16(frame.ip);
                frame.ip += 2;
                bool is_const = ch.code[frame.ip++] != 0;
                const std::string& name = ch.constants[idx].str_val;
                Value val = pop(line);
                globals_[name] = GlobalEntry{std::move(val), is_const};
                break;
            }
            case OpCode::OP_GET_GLOBAL: {
                uint16_t idx = ch.read_u16(frame.ip);
                frame.ip += 2;
                const std::string& name = ch.constants[idx].str_val;
                auto it = globals_.find(name);
                if (it == globals_.end()) {
                    throw FirePotError("runtime", line, 0, "undefined identifier '" + name + "'");
                }
                stack_.push_back(it->second.value);
                break;
            }
            case OpCode::OP_SET_GLOBAL: {
                uint16_t idx = ch.read_u16(frame.ip);
                frame.ip += 2;
                const std::string& name = ch.constants[idx].str_val;
                auto it = globals_.find(name);
                if (it == globals_.end()) {
                    throw FirePotError("runtime", line, 0, "undefined identifier '" + name + "'");
                }
                if (it->second.is_const) {
                    throw FirePotError("runtime", line, 0, "cannot reassign const '" + name + "'");
                }
                it->second.value = peek(0, line);
                break;
            }
            case OpCode::OP_ADD: {
                Value b = pop(line);
                Value a = pop(line);
                if (a.kind == ValueKind::String && b.kind == ValueKind::String) {
                    stack_.push_back(Value::make_string(a.str_val + b.str_val));
                } else if (a.is_number() && b.is_number()) {
                    if (a.kind == ValueKind::Float || b.kind == ValueKind::Float) {
                        stack_.push_back(Value::make_float(a.as_double() + b.as_double()));
                    } else {
                        stack_.push_back(Value::make_int(a.as_int64() + b.as_int64()));
                    }
                } else {
                    throw FirePotError("runtime", line, 0,
                                       "cannot add '" + a.type_name() + "' and '" + b.type_name() + "'");
                }
                break;
            }
            case OpCode::OP_SUB: {
                Value b = pop(line);
                Value a = pop(line);
                if (!a.is_number() || !b.is_number()) {
                    throw FirePotError("runtime", line, 0, "operator '-' requires numbers");
                }
                if (a.kind == ValueKind::Float || b.kind == ValueKind::Float) {
                    stack_.push_back(Value::make_float(a.as_double() - b.as_double()));
                } else {
                    stack_.push_back(Value::make_int(a.as_int64() - b.as_int64()));
                }
                break;
            }
            case OpCode::OP_MUL: {
                Value b = pop(line);
                Value a = pop(line);
                if (!a.is_number() || !b.is_number()) {
                    throw FirePotError("runtime", line, 0, "operator '*' requires numbers");
                }
                if (a.kind == ValueKind::Float || b.kind == ValueKind::Float) {
                    stack_.push_back(Value::make_float(a.as_double() * b.as_double()));
                } else {
                    stack_.push_back(Value::make_int(a.as_int64() * b.as_int64()));
                }
                break;
            }
            case OpCode::OP_DIV: {
                Value b = pop(line);
                Value a = pop(line);
                if (!a.is_number() || !b.is_number()) {
                    throw FirePotError("runtime", line, 0, "operator '/' requires numbers");
                }
                if (a.kind == ValueKind::Float || b.kind == ValueKind::Float) {
                    double rhs = b.as_double();
                    if (rhs == 0.0) throw FirePotError("runtime", line, 0, "division by zero");
                    stack_.push_back(Value::make_float(a.as_double() / rhs));
                } else {
                    int64_t rhs = b.as_int64();
                    if (rhs == 0) throw FirePotError("runtime", line, 0, "division by zero");
                    stack_.push_back(Value::make_int(a.as_int64() / rhs));
                }
                break;
            }
            case OpCode::OP_MOD: {
                Value b = pop(line);
                Value a = pop(line);
                if (!a.is_integer_like() || !b.is_integer_like()) {
                    throw FirePotError("runtime", line, 0, "operator '%' requires integers");
                }
                int64_t rhs = b.as_int64();
                if (rhs == 0) throw FirePotError("runtime", line, 0, "modulo by zero");
                stack_.push_back(Value::make_int(a.as_int64() % rhs));
                break;
            }
            case OpCode::OP_NEG: {
                Value a = pop(line);
                if (a.kind == ValueKind::Float) {
                    stack_.push_back(Value::make_float(-a.float_val));
                } else if (a.is_integer_like()) {
                    stack_.push_back(Value::make_int(-a.as_int64()));
                } else {
                    throw FirePotError("runtime", line, 0, "unary '-' requires a number");
                }
                break;
            }
            case OpCode::OP_BIT_AND: {
                Value b = pop(line);
                Value a = pop(line);
                if (!a.is_integer_like() || !b.is_integer_like()) {
                    throw FirePotError("runtime", line, 0, "operator '&' requires integers or bytes");
                }
                stack_.push_back(Value::make_int(a.as_int64() & b.as_int64()));
                break;
            }
            case OpCode::OP_BIT_OR: {
                Value b = pop(line);
                Value a = pop(line);
                if (!a.is_integer_like() || !b.is_integer_like()) {
                    throw FirePotError("runtime", line, 0, "operator '|' requires integers or bytes");
                }
                stack_.push_back(Value::make_int(a.as_int64() | b.as_int64()));
                break;
            }
            case OpCode::OP_BIT_XOR: {
                Value b = pop(line);
                Value a = pop(line);
                if (!a.is_integer_like() || !b.is_integer_like()) {
                    throw FirePotError("runtime", line, 0, "operator '^' requires integers or bytes");
                }
                stack_.push_back(Value::make_int(a.as_int64() ^ b.as_int64()));
                break;
            }
            case OpCode::OP_BIT_NOT: {
                Value a = pop(line);
                if (!a.is_integer_like()) {
                    throw FirePotError("runtime", line, 0, "operator '~' requires an integer or byte");
                }
                if (a.kind == ValueKind::Byte) {
                    stack_.push_back(Value::make_byte(static_cast<uint8_t>(~a.byte_val)));
                } else {
                    stack_.push_back(Value::make_int(~a.int_val));
                }
                break;
            }
            case OpCode::OP_SHL: {
                Value b = pop(line);
                Value a = pop(line);
                if (!a.is_integer_like() || !b.is_integer_like()) {
                    throw FirePotError("runtime", line, 0, "operator '<<' requires integers or bytes");
                }
                int64_t shift = b.as_int64();
                if (shift < 0 || shift >= 64) {
                    throw FirePotError("runtime", line, 0, "shift count out of range [0, 63]");
                }
                uint64_t res = static_cast<uint64_t>(a.as_int64()) << static_cast<unsigned>(shift);
                stack_.push_back(Value::make_int(static_cast<int64_t>(res)));
                break;
            }
            case OpCode::OP_SHR: {
                Value b = pop(line);
                Value a = pop(line);
                if (!a.is_integer_like() || !b.is_integer_like()) {
                    throw FirePotError("runtime", line, 0, "operator '>>' requires integers or bytes");
                }
                int64_t shift = b.as_int64();
                if (shift < 0 || shift >= 64) {
                    throw FirePotError("runtime", line, 0, "shift count out of range [0, 63]");
                }
                uint64_t res = static_cast<uint64_t>(a.as_int64()) >> static_cast<unsigned>(shift);
                stack_.push_back(Value::make_int(static_cast<int64_t>(res)));
                break;
            }
            case OpCode::OP_EQ: {
                Value b = pop(line);
                Value a = pop(line);
                stack_.push_back(Value::make_bool(a.equals(b)));
                break;
            }
            case OpCode::OP_NEQ: {
                Value b = pop(line);
                Value a = pop(line);
                stack_.push_back(Value::make_bool(!a.equals(b)));
                break;
            }
            case OpCode::OP_LT:
            case OpCode::OP_LE:
            case OpCode::OP_GT:
            case OpCode::OP_GE: {
                Value b = pop(line);
                Value a = pop(line);
                bool res = false;
                if (a.is_number() && b.is_number()) {
                    if (a.kind == ValueKind::Float || b.kind == ValueKind::Float) {
                        double da = a.as_double();
                        double db = b.as_double();
                        if (op == OpCode::OP_LT) res = da < db;
                        else if (op == OpCode::OP_LE) res = da <= db;
                        else if (op == OpCode::OP_GT) res = da > db;
                        else res = da >= db;
                    } else {
                        int64_t ia = a.as_int64();
                        int64_t ib = b.as_int64();
                        if (op == OpCode::OP_LT) res = ia < ib;
                        else if (op == OpCode::OP_LE) res = ia <= ib;
                        else if (op == OpCode::OP_GT) res = ia > ib;
                        else res = ia >= ib;
                    }
                } else if (a.kind == ValueKind::String && b.kind == ValueKind::String) {
                    if (op == OpCode::OP_LT) res = a.str_val < b.str_val;
                    else if (op == OpCode::OP_LE) res = a.str_val <= b.str_val;
                    else if (op == OpCode::OP_GT) res = a.str_val > b.str_val;
                    else res = a.str_val >= b.str_val;
                } else {
                    throw FirePotError("runtime", line, 0,
                                       "cannot compare '" + a.type_name() + "' and '" + b.type_name() + "'");
                }
                stack_.push_back(Value::make_bool(res));
                break;
            }
            case OpCode::OP_NOT: {
                Value a = pop(line);
                stack_.push_back(Value::make_bool(!a.is_truthy()));
                break;
            }
            case OpCode::OP_JUMP: {
                uint16_t target = ch.read_u16(frame.ip);
                frame.ip = target;
                break;
            }
            case OpCode::OP_JUMP_IF_FALSE: {
                uint16_t target = ch.read_u16(frame.ip);
                frame.ip += 2;
                Value cond = pop(line);
                if (!cond.is_truthy()) frame.ip = target;
                break;
            }
            case OpCode::OP_JUMP_IF_FALSE_PEEK: {
                uint16_t target = ch.read_u16(frame.ip);
                frame.ip += 2;
                if (!peek(0, line).is_truthy()) frame.ip = target;
                break;
            }
            case OpCode::OP_JUMP_IF_TRUE_PEEK: {
                uint16_t target = ch.read_u16(frame.ip);
                frame.ip += 2;
                if (peek(0, line).is_truthy()) frame.ip = target;
                break;
            }
            case OpCode::OP_CALL: {
                uint8_t argc = ch.code[frame.ip++];
                Value callee = peek(argc, line);
                call_value(callee, argc, line);
                break;
            }
            case OpCode::OP_RETURN: {
                Value result = pop(line);
                size_t base = frame.base_slot;
                frames_.pop_back();
                stack_.resize(base);
                if (frames_.empty()) {
                    return result;
                }
                stack_.push_back(std::move(result));
                break;
            }
            case OpCode::OP_BUILD_LIST: {
                uint16_t count = ch.read_u16(frame.ip);
                frame.ip += 2;
                std::vector<Value> items(count);
                for (int i = static_cast<int>(count) - 1; i >= 0; --i) {
                    items[static_cast<size_t>(i)] = pop(line);
                }
                stack_.push_back(Value::make_list(std::move(items)));
                break;
            }
            case OpCode::OP_LEN: {
                Value v = pop(line);
                if (v.kind == ValueKind::List && v.list_val) {
                    stack_.push_back(Value::make_int(static_cast<int64_t>(v.list_val->items.size())));
                } else if (v.kind == ValueKind::String) {
                    stack_.push_back(Value::make_int(static_cast<int64_t>(v.str_val.size())));
                } else {
                    throw FirePotError("runtime", line, 0, "cannot iterate over type '" + v.type_name() + "'");
                }
                break;
            }
            case OpCode::OP_GET_INDEX: {
                Value idx = pop(line);
                Value obj = pop(line);
                if (!idx.is_integer_like()) {
                    throw FirePotError("runtime", line, 0, "index must be an integer");
                }
                int64_t i = idx.as_int64();
                if (obj.kind == ValueKind::List && obj.list_val) {
                    if (i < 0 || static_cast<size_t>(i) >= obj.list_val->items.size()) {
                        throw FirePotError("runtime", line, 0, "list index out of bounds");
                    }
                    stack_.push_back(obj.list_val->items[static_cast<size_t>(i)]);
                } else if (obj.kind == ValueKind::String) {
                    if (i < 0 || static_cast<size_t>(i) >= obj.str_val.size()) {
                        throw FirePotError("runtime", line, 0, "string index out of bounds");
                    }
                    stack_.push_back(Value::make_byte(static_cast<uint8_t>(obj.str_val[static_cast<size_t>(i)])));
                } else {
                    throw FirePotError("runtime", line, 0, "type '" + obj.type_name() + "' is not indexable");
                }
                break;
            }
            case OpCode::OP_SET_INDEX: {
                Value val = pop(line);
                Value idx = pop(line);
                Value obj = pop(line);
                if (obj.kind != ValueKind::List || !obj.list_val) {
                    throw FirePotError("runtime", line, 0, "index assignment requires a list");
                }
                if (!idx.is_integer_like()) {
                    throw FirePotError("runtime", line, 0, "list index must be an integer");
                }
                int64_t i = idx.as_int64();
                if (i < 0 || static_cast<size_t>(i) >= obj.list_val->items.size()) {
                    throw FirePotError("runtime", line, 0, "list index out of bounds");
                }
                obj.list_val->items[static_cast<size_t>(i)] = val;
                stack_.push_back(std::move(val));
                break;
            }
            case OpCode::OP_NEW_RECORD_NAMED: {
                uint16_t count = ch.read_u16(frame.ip);
                frame.ip += 2;
                std::vector<std::pair<std::string, Value>> pairs(count);
                for (int i = static_cast<int>(count) - 1; i >= 0; --i) {
                    Value fval = pop(line);
                    Value fname = pop(line);
                    pairs[static_cast<size_t>(i)] = {fname.str_val, std::move(fval)};
                }
                Value rtype_val = pop(line);
                if (rtype_val.kind != ValueKind::RecordType || !rtype_val.record_type_val) {
                    throw FirePotError("runtime", line, 0, "expected a record type for record initialization");
                }
                const auto& rt = rtype_val.record_type_val;
                auto rec = std::make_shared<RecordObj>();
                rec->type = rt;
                for (const auto& f : rt->fields) {
                    rec->fields[f] = Value::nil();
                }
                for (auto& [fname, fval] : pairs) {
                    if (rec->fields.find(fname) == rec->fields.end()) {
                        throw FirePotError("runtime", line, 0,
                                           "unknown field '" + fname + "' on record '" + rt->name + "'");
                    }
                    rec->fields[fname] = std::move(fval);
                }
                stack_.push_back(Value::make_record(std::move(rec)));
                break;
            }
            case OpCode::OP_GET_FIELD: {
                uint16_t idx = ch.read_u16(frame.ip);
                frame.ip += 2;
                const std::string& fname = ch.constants[idx].str_val;
                Value obj = pop(line);
                if (obj.kind != ValueKind::Record || !obj.record_val) {
                    throw FirePotError("runtime", line, 0,
                                       "cannot access field '" + fname + "' on type '" + obj.type_name() + "'");
                }
                auto it = obj.record_val->fields.find(fname);
                if (it == obj.record_val->fields.end()) {
                    throw FirePotError("runtime", line, 0,
                                       "record '" + obj.record_val->type->name + "' has no field '" + fname + "'");
                }
                stack_.push_back(it->second);
                break;
            }
            case OpCode::OP_SET_FIELD: {
                uint16_t idx = ch.read_u16(frame.ip);
                frame.ip += 2;
                const std::string& fname = ch.constants[idx].str_val;
                Value val = pop(line);
                Value obj = pop(line);
                if (obj.kind != ValueKind::Record || !obj.record_val) {
                    throw FirePotError("runtime", line, 0,
                                       "cannot set field '" + fname + "' on type '" + obj.type_name() + "'");
                }
                auto it = obj.record_val->fields.find(fname);
                if (it == obj.record_val->fields.end()) {
                    throw FirePotError("runtime", line, 0,
                                       "record '" + obj.record_val->type->name + "' has no field '" + fname + "'");
                }
                it->second = val;
                stack_.push_back(std::move(val));
                break;
            }
        }
    }

    return Value::nil();
}

} // namespace firepot
