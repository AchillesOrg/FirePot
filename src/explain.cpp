#include "explain.hpp"
#include "ast.hpp"
#include "bytecode.hpp"
#include "compiler.hpp"
#include "lexer.hpp"
#include "parser.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace firepot {

namespace {

struct LineBytecodeStats {
    std::vector<std::string> ops;
    size_t byte_count = 0;
    int net_stack = 0;
    int peak_stack = 0;
};

std::unordered_map<int, LineBytecodeStats> analyze_chunk_by_line(const Chunk& chunk) {
    std::unordered_map<int, LineBytecodeStats> stats;
    size_t offset = 0;
    while (offset < chunk.code.size()) {
        int line = chunk.lines[offset];
        OpCode op = static_cast<OpCode>(chunk.code[offset]);
        size_t sz = opcode_size(op);
        uint16_t operand = 0;
        if (op == OpCode::OP_CALL && offset + 1 < chunk.code.size()) {
            operand = chunk.code[offset + 1];
        } else if ((op == OpCode::OP_BUILD_LIST || op == OpCode::OP_NEW_RECORD_NAMED) &&
                   offset + 2 < chunk.code.size()) {
            operand = chunk.read_u16(offset + 1);
        }

        auto& st = stats[line];
        st.ops.push_back(opcode_name(op));
        st.byte_count += sz;
        st.net_stack += opcode_stack_effect(op, operand);
        if (st.net_stack > st.peak_stack) {
            st.peak_stack = st.net_stack;
        }
        offset += sz;
    }
    return stats;
}

std::vector<std::string> split_lines(const std::string& src) {
    std::vector<std::string> lines;
    std::istringstream iss(src);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t')) ++start;
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t')) --end;
    return s.substr(start, end - start);
}

class Explainer {
public:
    Explainer(const std::vector<std::string>& source_lines,
              const CompiledProgram& compiled)
        : lines_(source_lines), compiled_(compiled) {
        chunk_stats_["<main>"] = analyze_chunk_by_line(compiled.main_proc->chunk);
        for (const auto& p : compiled.procs) {
            chunk_stats_[p->name] = analyze_chunk_by_line(p->chunk);
        }
    }

    std::string run(const AstProgram& ast, const std::string& filename) {
        std::ostringstream out;
        size_t total_bytes = compiled_.main_proc->chunk.code.size();
        size_t total_consts = compiled_.main_proc->chunk.constants.size();
        for (const auto& p : compiled_.procs) {
            total_bytes += p->chunk.code.size();
            total_consts += p->chunk.constants.size();
        }

        out << "=== FirePot Explain Mode: " << filename << " ===\n";
        out << "Summary: " << ast.statements.size() << " top-level statement(s), "
            << compiled_.procs.size() << " proc(s), "
            << total_bytes << " bytes of bytecode, "
            << total_consts << " constant(s)\n";
        out << "Memory model: stack-based VM; nil/bool/byte/int/float stored inline by value; "
               "list/record/proc heap-allocated via shared_ptr.\n\n";

        current_chunk_ = "<main>";
        scope_depth_ = 0;
        for (const auto& stmt : ast.statements) {
            explain_stmt(*stmt, 0, out);
        }

        out << "=== End of Explain (" << total_bytes << " total bytecode bytes) ===\n";
        return out.str();
    }

private:
    std::string infer_expr_type(const Expr& expr) const {
        return std::visit([&](const auto& node) -> std::string {
            using T = std::decay_t<decltype(node)>;
            if constexpr (std::is_same_v<T, NilExpr>) return "nil";
            else if constexpr (std::is_same_v<T, BoolExpr>) return "bool";
            else if constexpr (std::is_same_v<T, IntExpr>) return "int";
            else if constexpr (std::is_same_v<T, FloatExpr>) return "float";
            else if constexpr (std::is_same_v<T, StringExpr>) return "string";
            else if constexpr (std::is_same_v<T, ListExpr>) return "list (heap)";
            else if constexpr (std::is_same_v<T, RecordInitExpr>) return "record " + node.type_name + " (heap)";
            else if constexpr (std::is_same_v<T, IdentExpr>) {
                auto it = var_types_.find(node.name);
                if (it != var_types_.end()) return it->second;
                return "dynamic";
            } else if constexpr (std::is_same_v<T, UnaryExpr>) {
                if (node.op == TokenKind::Bang) return "bool";
                if (node.op == TokenKind::Tilde) return "int/byte";
                return infer_expr_type(*node.operand);
            } else if constexpr (std::is_same_v<T, BinaryExpr>) {
                switch (node.op) {
                    case TokenKind::EqEq:
                    case TokenKind::BangEq:
                    case TokenKind::Less:
                    case TokenKind::LessEq:
                    case TokenKind::Greater:
                    case TokenKind::GreaterEq:
                    case TokenKind::AndAnd:
                    case TokenKind::OrOr:
                        return "bool";
                    case TokenKind::Amp:
                    case TokenKind::Pipe:
                    case TokenKind::Caret:
                    case TokenKind::ShiftLeft:
                    case TokenKind::ShiftRight:
                    case TokenKind::Percent:
                        return "int";
                    default: {
                        std::string lt = infer_expr_type(*node.left);
                        std::string rt = infer_expr_type(*node.right);
                        if (lt == "float" || rt == "float") return "float";
                        if (lt == "string" && rt == "string") return "string";
                        if (lt == "int" && rt == "int") return "int";
                        return "dynamic";
                    }
                }
            } else if constexpr (std::is_same_v<T, CallExpr>) {
                if (const auto* id = std::get_if<IdentExpr>(&node.callee->node)) {
                    if (id->name == "hex" || id->name == "bin" || id->name == "str" ||
                        id->name == "typeof" || id->name == "read_file") return "string";
                    if (id->name == "len" || id->name == "push" || id->name == "clock_ms" ||
                        id->name == "int") return "int";
                    if (id->name == "byte") return "byte";
                    if (id->name == "float") return "float";
                    if (id->name == "write_file" || id->name == "assert") return "bool";
                    if (id->name == "print" || id->name == "println") return "nil";
                    if (record_fields_.count(id->name)) return "record " + id->name + " (heap)";
                }
                return "dynamic";
            } else if constexpr (std::is_same_v<T, AssignExpr>) {
                return infer_expr_type(*node.value);
            } else {
                return "dynamic";
            }
        }, expr.node);
    }

    std::string describe_expr(const Expr& expr) const {
        return std::visit([&](const auto& node) -> std::string {
            using T = std::decay_t<decltype(node)>;
            if constexpr (std::is_same_v<T, NilExpr>) return "nil";
            else if constexpr (std::is_same_v<T, BoolExpr>) return node.value ? "true" : "false";
            else if constexpr (std::is_same_v<T, IntExpr>) return node.raw.empty() ? std::to_string(node.value) : node.raw;
            else if constexpr (std::is_same_v<T, FloatExpr>) {
                std::ostringstream oss;
                oss << node.value;
                return oss.str();
            } else if constexpr (std::is_same_v<T, StringExpr>) return "\"" + node.value + "\"";
            else if constexpr (std::is_same_v<T, IdentExpr>) return node.name;
            else if constexpr (std::is_same_v<T, UnaryExpr>) {
                return std::string(token_kind_name(node.op)) + describe_expr(*node.operand);
            } else if constexpr (std::is_same_v<T, BinaryExpr>) {
                return describe_expr(*node.left) + " " + token_kind_name(node.op) + " " + describe_expr(*node.right);
            } else if constexpr (std::is_same_v<T, CallExpr>) {
                return describe_expr(*node.callee) + "(" + std::to_string(node.args.size()) + " arg(s))";
            } else if constexpr (std::is_same_v<T, ListExpr>) {
                return "[" + std::to_string(node.elements.size()) + " element(s)]";
            } else if constexpr (std::is_same_v<T, IndexExpr>) {
                return describe_expr(*node.object) + "[" + describe_expr(*node.index) + "]";
            } else if constexpr (std::is_same_v<T, FieldExpr>) {
                return describe_expr(*node.object) + "." + node.field;
            } else if constexpr (std::is_same_v<T, RecordInitExpr>) {
                return node.type_name + " { " + std::to_string(node.fields.size()) + " field(s) }";
            } else if constexpr (std::is_same_v<T, AssignExpr>) {
                return describe_expr(*node.target) + " " + token_kind_name(node.op) + " " + describe_expr(*node.value);
            }
        }, expr.node);
    }

    std::string source_snippet(int line) const {
        if (line >= 1 && static_cast<size_t>(line) <= lines_.size()) {
            return trim(lines_[static_cast<size_t>(line - 1)]);
        }
        return "";
    }

    std::string format_bytecode_info(int line) const {
        auto cit = chunk_stats_.find(current_chunk_);
        if (cit == chunk_stats_.end()) return "bytecode: 0 ops";
        auto lit = cit->second.find(line);
        if (lit == cit->second.end()) return "bytecode: (folded/inline)";
        const auto& st = lit->second;
        std::ostringstream oss;
        oss << "bytecode: " << st.ops.size() << " op(s), " << st.byte_count << " byte(s) [";
        size_t limit = std::min<size_t>(st.ops.size(), 6);
        for (size_t i = 0; i < limit; ++i) {
            if (i > 0) oss << ", ";
            oss << st.ops[i];
        }
        if (st.ops.size() > limit) oss << ", ...";
        oss << "] | stack: peak +" << st.peak_stack
            << ", net " << (st.net_stack >= 0 ? "+" : "") << st.net_stack;
        return oss.str();
    }

    void explain_stmt(const Stmt& stmt, int indent, std::ostringstream& out) {
        std::string pad(static_cast<size_t>(indent) * 2, ' ');
        int line = stmt.line;
        std::string snippet = source_snippet(line);

        std::visit([&](const auto& node) {
            using T = std::decay_t<decltype(node)>;
            if constexpr (std::is_same_v<T, VarStmt>) {
                std::string ty = node.initializer ? infer_expr_type(*node.initializer) : "nil";
                var_types_[node.name] = ty;
                std::string storage = (scope_depth_ == 0) ? "global table" : "local stack slot";
                out << pad << "L" << line << ": " << snippet << "\n";
                out << pad << "  -> Declares " << (node.is_const ? "immutable const" : "mutable var")
                    << " '" << node.name << "' (inferred type: " << ty << ", storage: " << storage << ")\n";
                out << pad << "  -> " << format_bytecode_info(line) << "\n";
            } else if constexpr (std::is_same_v<T, RecordStmt>) {
                record_fields_[node.name] = node.fields;
                out << pad << "L" << line << ": " << snippet << "\n";
                out << pad << "  -> Defines record schema '" << node.name << "' with "
                    << node.fields.size() << " field(s): ";
                for (size_t i = 0; i < node.fields.size(); ++i) {
                    if (i > 0) out << ", ";
                    out << node.fields[i];
                }
                out << " (instances heap-allocated as RecordObj)\n";
                out << pad << "  -> " << format_bytecode_info(line) << "\n";
            } else if constexpr (std::is_same_v<T, ProcStmt>) {
                out << pad << "L" << line << ": " << snippet << "\n";
                out << pad << "  -> Defines procedure '" << node.name << "' taking "
                    << node.params.size() << " parameter(s)";
                if (!node.params.empty()) {
                    out << " (";
                    for (size_t i = 0; i < node.params.size(); ++i) {
                        if (i > 0) out << ", ";
                        out << node.params[i] << " -> local slot " << (i + 1);
                    }
                    out << ")";
                }
                out << "; compiled to dedicated bytecode chunk\n";
                out << pad << "  -> " << format_bytecode_info(line) << "\n";

                std::string prev_chunk = current_chunk_;
                int prev_depth = scope_depth_;
                current_chunk_ = node.name;
                scope_depth_ = 1;
                for (const auto& s : node.body) {
                    explain_stmt(*s, indent + 1, out);
                }
                current_chunk_ = prev_chunk;
                scope_depth_ = prev_depth;
            } else if constexpr (std::is_same_v<T, IfStmt>) {
                out << pad << "L" << line << ": " << snippet << "\n";
                out << pad << "  -> Conditional branch on (" << describe_expr(*node.condition)
                    << ") [type: " << infer_expr_type(*node.condition) << "]"
                    << (node.else_branch ? " with else branch" : "") << "\n";
                out << pad << "  -> " << format_bytecode_info(line) << "\n";
                explain_stmt(*node.then_branch, indent + 1, out);
                if (node.else_branch) {
                    explain_stmt(*node.else_branch, indent + 1, out);
                }
            } else if constexpr (std::is_same_v<T, WhileStmt>) {
                out << pad << "L" << line << ": " << snippet << "\n";
                out << pad << "  -> While loop testing (" << describe_expr(*node.condition)
                    << ") on each iteration\n";
                out << pad << "  -> " << format_bytecode_info(line) << "\n";
                explain_stmt(*node.body, indent + 1, out);
            } else if constexpr (std::is_same_v<T, ForRangeStmt>) {
                var_types_[node.var_name] = "int";
                out << pad << "L" << line << ": " << snippet << "\n";
                out << pad << "  -> Range loop binding local '" << node.var_name << "' (int) from "
                    << describe_expr(*node.start) << (node.inclusive ? " ..= " : " .. ")
                    << describe_expr(*node.end) << " (uses 2 local slots: end bound + counter)\n";
                out << pad << "  -> " << format_bytecode_info(line) << "\n";
                int prev_depth = scope_depth_;
                scope_depth_++;
                explain_stmt(*node.body, indent + 1, out);
                scope_depth_ = prev_depth;
            } else if constexpr (std::is_same_v<T, ForInStmt>) {
                var_types_[node.var_name] = "dynamic";
                out << pad << "L" << line << ": " << snippet << "\n";
                out << pad << "  -> Collection loop binding local '" << node.var_name
                    << "' over " << describe_expr(*node.iterable)
                    << " (uses 3 local slots: iterable, index, element)\n";
                out << pad << "  -> " << format_bytecode_info(line) << "\n";
                int prev_depth = scope_depth_;
                scope_depth_++;
                explain_stmt(*node.body, indent + 1, out);
                scope_depth_ = prev_depth;
            } else if constexpr (std::is_same_v<T, BlockStmt>) {
                int prev_depth = scope_depth_;
                scope_depth_++;
                for (const auto& s : node.statements) {
                    explain_stmt(*s, indent, out);
                }
                scope_depth_ = prev_depth;
            } else if constexpr (std::is_same_v<T, ReturnStmt>) {
                out << pad << "L" << line << ": " << snippet << "\n";
                if (node.value) {
                    out << pad << "  -> Returns " << describe_expr(*node.value)
                        << " (type: " << infer_expr_type(*node.value)
                        << "), unwinding call frame stack\n";
                } else {
                    out << pad << "  -> Returns nil, unwinding call frame stack\n";
                }
                out << pad << "  -> " << format_bytecode_info(line) << "\n";
            } else if constexpr (std::is_same_v<T, BreakStmt>) {
                out << pad << "L" << line << ": " << snippet << "\n";
                out << pad << "  -> Breaks out of enclosing loop, popping loop-local stack slots\n";
                out << pad << "  -> " << format_bytecode_info(line) << "\n";
            } else if constexpr (std::is_same_v<T, ContinueStmt>) {
                out << pad << "L" << line << ": " << snippet << "\n";
                out << pad << "  -> Jumps to next loop iteration, popping loop-local stack slots\n";
                out << pad << "  -> " << format_bytecode_info(line) << "\n";
            } else if constexpr (std::is_same_v<T, ExprStmt>) {
                out << pad << "L" << line << ": " << snippet << "\n";
                out << pad << "  -> Evaluates " << describe_expr(*node.expr)
                    << " (result type: " << infer_expr_type(*node.expr) << ", discarded via OP_POP)\n";
                out << pad << "  -> " << format_bytecode_info(line) << "\n";
            }
        }, stmt.node);
    }

    const std::vector<std::string>& lines_;
    const CompiledProgram& compiled_;
    std::unordered_map<std::string, std::unordered_map<int, LineBytecodeStats>> chunk_stats_;
    std::unordered_map<std::string, std::string> var_types_;
    std::unordered_map<std::string, std::vector<std::string>> record_fields_;
    std::string current_chunk_;
    int scope_depth_ = 0;
};

} // namespace

std::string explain_source(const std::string& source, const std::string& filename) {
    Lexer lexer(source);
    auto tokens = lexer.tokenize();
    Parser parser(std::move(tokens));
    auto ast = parser.parse();
    Compiler compiler;
    auto compiled = compiler.compile(ast, false);

    auto lines = split_lines(source);
    Explainer explainer(lines, compiled);
    return explainer.run(ast, filename);
}

} // namespace firepot
