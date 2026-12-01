#pragma once

#include "ast.hpp"
#include "bytecode.hpp"

#include <memory>
#include <string>
#include <vector>

namespace firepot {

class Compiler {
public:
    CompiledProgram compile(const AstProgram& program, bool repl_mode = false);

private:
    struct Local {
        std::string name;
        int depth = 0;
        bool is_const = false;
    };

    struct LoopContext {
        int scope_depth = 0;
        bool has_continue_target = false;
        size_t continue_target = 0;
        std::vector<size_t> break_jumps;
        std::vector<size_t> continue_jumps;
    };

    struct FnContext {
        std::shared_ptr<ProcObj> proc;
        std::vector<Local> locals;
        int scope_depth = 0;
        std::vector<LoopContext> loops;
        bool is_main = false;
    };

    FnContext& current();
    Chunk& chunk();

    void begin_scope();
    void end_scope(int line);
    uint16_t add_local(const std::string& name, bool is_const, int line);
    int resolve_local(const std::string& name) const;
    size_t emit_jump(OpCode op, int line);
    void patch_jump(size_t jump_operand_offset, int line);
    void pop_locals_to_depth(int target_depth, int line);

    void compile_stmt(const Stmt& stmt);
    void compile_expr(const Expr& expr);
    void emit_compound_op(TokenKind op, int line);

    std::vector<FnContext> fn_stack_;
    std::vector<std::shared_ptr<ProcObj>> all_procs_;
};

} // namespace firepot
