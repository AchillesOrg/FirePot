#include "compiler.hpp"
#include "error.hpp"

#include <limits>

namespace firepot {

Compiler::FnContext& Compiler::current() {
    return fn_stack_.back();
}

Chunk& Compiler::chunk() {
    return current().proc->chunk;
}

void Compiler::begin_scope() {
    current().scope_depth++;
}

void Compiler::end_scope(int line) {
    auto& ctx = current();
    ctx.scope_depth--;
    while (!ctx.locals.empty() && ctx.locals.back().depth > ctx.scope_depth) {
        chunk().emit(OpCode::OP_POP, line);
        ctx.locals.pop_back();
    }
}

void Compiler::pop_locals_to_depth(int target_depth, int line) {
    const auto& locals = current().locals;
    for (int i = static_cast<int>(locals.size()) - 1; i >= 0; --i) {
        if (locals[static_cast<size_t>(i)].depth > target_depth) {
            chunk().emit(OpCode::OP_POP, line);
        } else {
            break;
        }
    }
}

uint16_t Compiler::add_local(const std::string& name, bool is_const, int line) {
    auto& ctx = current();
    for (int i = static_cast<int>(ctx.locals.size()) - 1; i >= 0; --i) {
        const auto& loc = ctx.locals[static_cast<size_t>(i)];
        if (loc.depth < ctx.scope_depth) break;
        if (!name.empty() && loc.name == name) {
            throw FirePotError("compiler", line, 0, "variable '" + name + "' already declared in this scope");
        }
    }
    if (ctx.locals.size() >= std::numeric_limits<uint16_t>::max()) {
        throw FirePotError("compiler", line, 0, "too many local variables in function");
    }
    uint16_t slot = static_cast<uint16_t>(ctx.locals.size());
    ctx.locals.push_back(Local{name, ctx.scope_depth, is_const});
    return slot;
}

int Compiler::resolve_local(const std::string& name) const {
    const auto& locals = fn_stack_.back().locals;
    for (int i = static_cast<int>(locals.size()) - 1; i >= 0; --i) {
        if (locals[static_cast<size_t>(i)].name == name) {
            return i;
        }
    }
    return -1;
}

size_t Compiler::emit_jump(OpCode op, int line) {
    chunk().emit(op, line);
    return chunk().emit_u16(0xFFFF, line);
}

void Compiler::patch_jump(size_t jump_operand_offset, int line) {
    size_t target = chunk().code.size();
    if (target > std::numeric_limits<uint16_t>::max()) {
        throw FirePotError("compiler", line, 0, "bytecode chunk exceeds 65535 bytes");
    }
    chunk().patch_u16(jump_operand_offset, static_cast<uint16_t>(target));
}

CompiledProgram Compiler::compile(const AstProgram& program, bool repl_mode) {
    fn_stack_.clear();
    all_procs_.clear();

    auto main_proc = std::make_shared<ProcObj>();
    main_proc->name = "<main>";

    FnContext main_ctx;
    main_ctx.proc = main_proc;
    main_ctx.scope_depth = 0;
    main_ctx.is_main = true;
    main_ctx.locals.push_back(Local{"", 0, true}); // slot 0 reserved for <main>
    fn_stack_.push_back(std::move(main_ctx));

    for (size_t i = 0; i < program.statements.size(); ++i) {
        const auto& stmt = *program.statements[i];
        bool is_last = (i + 1 == program.statements.size());
        if (repl_mode && is_last && std::holds_alternative<ExprStmt>(stmt.node)) {
            const auto& es = std::get<ExprStmt>(stmt.node);
            compile_expr(*es.expr);
            chunk().emit(OpCode::OP_RETURN, stmt.line);
            CompiledProgram out;
            out.main_proc = main_proc;
            out.procs = std::move(all_procs_);
            fn_stack_.pop_back();
            return out;
        }
        compile_stmt(stmt);
    }

    int last_line = program.statements.empty() ? 1 : program.statements.back()->line;
    chunk().emit(OpCode::OP_NIL, last_line);
    chunk().emit(OpCode::OP_RETURN, last_line);

    fn_stack_.pop_back();

    CompiledProgram out;
    out.main_proc = main_proc;
    out.procs = std::move(all_procs_);
    return out;
}

void Compiler::compile_stmt(const Stmt& stmt) {
    int line = stmt.line;
    std::visit([&](const auto& node) {
        using T = std::decay_t<decltype(node)>;
        if constexpr (std::is_same_v<T, ExprStmt>) {
            compile_expr(*node.expr);
            chunk().emit(OpCode::OP_POP, line);
        } else if constexpr (std::is_same_v<T, VarStmt>) {
            if (node.initializer) {
                compile_expr(*node.initializer);
            } else {
                chunk().emit(OpCode::OP_NIL, line);
            }
            if (current().scope_depth > 0) {
                add_local(node.name, node.is_const, line);
            } else {
                uint16_t name_idx = chunk().add_constant(Value::make_string(node.name));
                chunk().emit(OpCode::OP_DEF_GLOBAL, line);
                chunk().emit_u16(name_idx, line);
                chunk().emit_u8(node.is_const ? 1 : 0, line);
            }
        } else if constexpr (std::is_same_v<T, BlockStmt>) {
            begin_scope();
            for (const auto& s : node.statements) {
                compile_stmt(*s);
            }
            end_scope(line);
        } else if constexpr (std::is_same_v<T, IfStmt>) {
            compile_expr(*node.condition);
            size_t else_jump = emit_jump(OpCode::OP_JUMP_IF_FALSE, line);
            compile_stmt(*node.then_branch);
            if (node.else_branch) {
                size_t end_jump = emit_jump(OpCode::OP_JUMP, line);
                patch_jump(else_jump, line);
                compile_stmt(*node.else_branch);
                patch_jump(end_jump, line);
            } else {
                patch_jump(else_jump, line);
            }
        } else if constexpr (std::is_same_v<T, WhileStmt>) {
            size_t loop_start = chunk().code.size();
            LoopContext loop;
            loop.scope_depth = current().scope_depth;
            loop.has_continue_target = true;
            loop.continue_target = loop_start;
            current().loops.push_back(loop);

            compile_expr(*node.condition);
            size_t exit_jump = emit_jump(OpCode::OP_JUMP_IF_FALSE, line);

            compile_stmt(*node.body);

            chunk().emit(OpCode::OP_JUMP, line);
            chunk().emit_u16(static_cast<uint16_t>(loop_start), line);

            patch_jump(exit_jump, line);
            auto finished = current().loops.back();
            current().loops.pop_back();
            for (size_t bj : finished.break_jumps) {
                patch_jump(bj, line);
            }
        } else if constexpr (std::is_same_v<T, ForRangeStmt>) {
            begin_scope();
            // Hidden end local
            compile_expr(*node.end);
            uint16_t end_slot = add_local("", true, line);
            // Loop variable initialized to start
            compile_expr(*node.start);
            uint16_t var_slot = add_local(node.var_name, false, line);

            size_t loop_start = chunk().code.size();
            chunk().emit(OpCode::OP_GET_LOCAL, line);
            chunk().emit_u16(var_slot, line);
            chunk().emit(OpCode::OP_GET_LOCAL, line);
            chunk().emit_u16(end_slot, line);
            chunk().emit(node.inclusive ? OpCode::OP_LE : OpCode::OP_LT, line);
            size_t exit_jump = emit_jump(OpCode::OP_JUMP_IF_FALSE, line);

            LoopContext loop;
            loop.scope_depth = current().scope_depth;
            loop.has_continue_target = false;
            current().loops.push_back(loop);

            compile_stmt(*node.body);

            // Continue lands right here before incrementing
            auto finished = current().loops.back();
            current().loops.pop_back();
            for (size_t cj : finished.continue_jumps) {
                patch_jump(cj, line);
            }

            // var_slot = var_slot + 1
            chunk().emit(OpCode::OP_GET_LOCAL, line);
            chunk().emit_u16(var_slot, line);
            uint16_t one_idx = chunk().add_constant(Value::make_int(1));
            chunk().emit(OpCode::OP_CONST, line);
            chunk().emit_u16(one_idx, line);
            chunk().emit(OpCode::OP_ADD, line);
            chunk().emit(OpCode::OP_SET_LOCAL, line);
            chunk().emit_u16(var_slot, line);
            chunk().emit(OpCode::OP_POP, line);

            chunk().emit(OpCode::OP_JUMP, line);
            chunk().emit_u16(static_cast<uint16_t>(loop_start), line);

            patch_jump(exit_jump, line);
            for (size_t bj : finished.break_jumps) {
                patch_jump(bj, line);
            }
            end_scope(line);
        } else if constexpr (std::is_same_v<T, ForInStmt>) {
            begin_scope();
            // Hidden iterable local
            compile_expr(*node.iterable);
            uint16_t iter_slot = add_local("", true, line);
            // Hidden index local = 0
            uint16_t zero_idx = chunk().add_constant(Value::make_int(0));
            chunk().emit(OpCode::OP_CONST, line);
            chunk().emit_u16(zero_idx, line);
            uint16_t idx_slot = add_local("", false, line);
            // Loop variable = nil
            chunk().emit(OpCode::OP_NIL, line);
            uint16_t var_slot = add_local(node.var_name, false, line);

            size_t loop_start = chunk().code.size();
            // if idx < len(iter)
            chunk().emit(OpCode::OP_GET_LOCAL, line);
            chunk().emit_u16(idx_slot, line);
            chunk().emit(OpCode::OP_GET_LOCAL, line);
            chunk().emit_u16(iter_slot, line);
            chunk().emit(OpCode::OP_LEN, line);
            chunk().emit(OpCode::OP_LT, line);
            size_t exit_jump = emit_jump(OpCode::OP_JUMP_IF_FALSE, line);

            // var = iter[idx]
            chunk().emit(OpCode::OP_GET_LOCAL, line);
            chunk().emit_u16(iter_slot, line);
            chunk().emit(OpCode::OP_GET_LOCAL, line);
            chunk().emit_u16(idx_slot, line);
            chunk().emit(OpCode::OP_GET_INDEX, line);
            chunk().emit(OpCode::OP_SET_LOCAL, line);
            chunk().emit_u16(var_slot, line);
            chunk().emit(OpCode::OP_POP, line);

            LoopContext loop;
            loop.scope_depth = current().scope_depth;
            loop.has_continue_target = false;
            current().loops.push_back(loop);

            compile_stmt(*node.body);

            auto finished = current().loops.back();
            current().loops.pop_back();
            for (size_t cj : finished.continue_jumps) {
                patch_jump(cj, line);
            }

            // idx = idx + 1
            chunk().emit(OpCode::OP_GET_LOCAL, line);
            chunk().emit_u16(idx_slot, line);
            uint16_t one_idx = chunk().add_constant(Value::make_int(1));
            chunk().emit(OpCode::OP_CONST, line);
            chunk().emit_u16(one_idx, line);
            chunk().emit(OpCode::OP_ADD, line);
            chunk().emit(OpCode::OP_SET_LOCAL, line);
            chunk().emit_u16(idx_slot, line);
            chunk().emit(OpCode::OP_POP, line);

            chunk().emit(OpCode::OP_JUMP, line);
            chunk().emit_u16(static_cast<uint16_t>(loop_start), line);

            patch_jump(exit_jump, line);
            for (size_t bj : finished.break_jumps) {
                patch_jump(bj, line);
            }
            end_scope(line);
        } else if constexpr (std::is_same_v<T, BreakStmt>) {
            if (current().loops.empty()) {
                throw FirePotError("compiler", line, 0, "'break' used outside of loop");
            }
            auto& loop = current().loops.back();
            pop_locals_to_depth(loop.scope_depth, line);
            size_t jump = emit_jump(OpCode::OP_JUMP, line);
            loop.break_jumps.push_back(jump);
        } else if constexpr (std::is_same_v<T, ContinueStmt>) {
            if (current().loops.empty()) {
                throw FirePotError("compiler", line, 0, "'continue' used outside of loop");
            }
            auto& loop = current().loops.back();
            pop_locals_to_depth(loop.scope_depth, line);
            if (loop.has_continue_target) {
                chunk().emit(OpCode::OP_JUMP, line);
                chunk().emit_u16(static_cast<uint16_t>(loop.continue_target), line);
            } else {
                size_t jump = emit_jump(OpCode::OP_JUMP, line);
                loop.continue_jumps.push_back(jump);
            }
        } else if constexpr (std::is_same_v<T, ReturnStmt>) {
            if (current().is_main) {
                throw FirePotError("compiler", line, 0, "'return' used outside of proc");
            }
            if (node.value) {
                compile_expr(*node.value);
            } else {
                chunk().emit(OpCode::OP_NIL, line);
            }
            chunk().emit(OpCode::OP_RETURN, line);
        } else if constexpr (std::is_same_v<T, ProcStmt>) {
            auto proc = std::make_shared<ProcObj>();
            proc->name = node.name;
            proc->params = node.params;
            all_procs_.push_back(proc);

            FnContext fn_ctx;
            fn_ctx.proc = proc;
            fn_ctx.scope_depth = 1;
            fn_ctx.is_main = false;
            fn_ctx.locals.push_back(Local{"", 0, true}); // slot 0 = callee
            for (const auto& p : node.params) {
                fn_ctx.locals.push_back(Local{p, 1, false});
            }
            fn_stack_.push_back(std::move(fn_ctx));

            for (const auto& s : node.body) {
                compile_stmt(*s);
            }
            chunk().emit(OpCode::OP_NIL, line);
            chunk().emit(OpCode::OP_RETURN, line);
            fn_stack_.pop_back();

            uint16_t proc_idx = chunk().add_constant(Value::make_proc(proc));
            chunk().emit(OpCode::OP_CONST, line);
            chunk().emit_u16(proc_idx, line);

            if (current().scope_depth > 0) {
                add_local(node.name, true, line);
            } else {
                uint16_t name_idx = chunk().add_constant(Value::make_string(node.name));
                chunk().emit(OpCode::OP_DEF_GLOBAL, line);
                chunk().emit_u16(name_idx, line);
                chunk().emit_u8(1, line);
            }
        } else if constexpr (std::is_same_v<T, RecordStmt>) {
            auto rt = std::make_shared<RecordTypeObj>();
            rt->name = node.name;
            rt->fields = node.fields;
            uint16_t rt_idx = chunk().add_constant(Value::make_record_type(rt));
            chunk().emit(OpCode::OP_CONST, line);
            chunk().emit_u16(rt_idx, line);

            if (current().scope_depth > 0) {
                add_local(node.name, true, line);
            } else {
                uint16_t name_idx = chunk().add_constant(Value::make_string(node.name));
                chunk().emit(OpCode::OP_DEF_GLOBAL, line);
                chunk().emit_u16(name_idx, line);
                chunk().emit_u8(1, line);
            }
        }
    }, stmt.node);
}

void Compiler::emit_compound_op(TokenKind op, int line) {
    switch (op) {
        case TokenKind::PlusEq: chunk().emit(OpCode::OP_ADD, line); break;
        case TokenKind::MinusEq: chunk().emit(OpCode::OP_SUB, line); break;
        case TokenKind::StarEq: chunk().emit(OpCode::OP_MUL, line); break;
        case TokenKind::SlashEq: chunk().emit(OpCode::OP_DIV, line); break;
        case TokenKind::AmpEq: chunk().emit(OpCode::OP_BIT_AND, line); break;
        case TokenKind::PipeEq: chunk().emit(OpCode::OP_BIT_OR, line); break;
        case TokenKind::CaretEq: chunk().emit(OpCode::OP_BIT_XOR, line); break;
        case TokenKind::ShlEq: chunk().emit(OpCode::OP_SHL, line); break;
        case TokenKind::ShrEq: chunk().emit(OpCode::OP_SHR, line); break;
        default: break;
    }
}

void Compiler::compile_expr(const Expr& expr) {
    int line = expr.line;
    std::visit([&](const auto& node) {
        using T = std::decay_t<decltype(node)>;
        if constexpr (std::is_same_v<T, NilExpr>) {
            chunk().emit(OpCode::OP_NIL, line);
        } else if constexpr (std::is_same_v<T, BoolExpr>) {
            chunk().emit(node.value ? OpCode::OP_TRUE : OpCode::OP_FALSE, line);
        } else if constexpr (std::is_same_v<T, IntExpr>) {
            uint16_t idx = chunk().add_constant(Value::make_int(node.value));
            chunk().emit(OpCode::OP_CONST, line);
            chunk().emit_u16(idx, line);
        } else if constexpr (std::is_same_v<T, FloatExpr>) {
            uint16_t idx = chunk().add_constant(Value::make_float(node.value));
            chunk().emit(OpCode::OP_CONST, line);
            chunk().emit_u16(idx, line);
        } else if constexpr (std::is_same_v<T, StringExpr>) {
            uint16_t idx = chunk().add_constant(Value::make_string(node.value));
            chunk().emit(OpCode::OP_CONST, line);
            chunk().emit_u16(idx, line);
        } else if constexpr (std::is_same_v<T, IdentExpr>) {
            int slot = resolve_local(node.name);
            if (slot >= 0) {
                chunk().emit(OpCode::OP_GET_LOCAL, line);
                chunk().emit_u16(static_cast<uint16_t>(slot), line);
            } else {
                uint16_t idx = chunk().add_constant(Value::make_string(node.name));
                chunk().emit(OpCode::OP_GET_GLOBAL, line);
                chunk().emit_u16(idx, line);
            }
        } else if constexpr (std::is_same_v<T, UnaryExpr>) {
            compile_expr(*node.operand);
            switch (node.op) {
                case TokenKind::Minus: chunk().emit(OpCode::OP_NEG, line); break;
                case TokenKind::Bang: chunk().emit(OpCode::OP_NOT, line); break;
                case TokenKind::Tilde: chunk().emit(OpCode::OP_BIT_NOT, line); break;
                default:
                    throw FirePotError("compiler", line, 0, "unexpected unary operator");
            }
        } else if constexpr (std::is_same_v<T, BinaryExpr>) {
            if (node.op == TokenKind::AndAnd) {
                compile_expr(*node.left);
                size_t short_jump = emit_jump(OpCode::OP_JUMP_IF_FALSE_PEEK, line);
                chunk().emit(OpCode::OP_POP, line);
                compile_expr(*node.right);
                patch_jump(short_jump, line);
                return;
            }
            if (node.op == TokenKind::OrOr) {
                compile_expr(*node.left);
                size_t short_jump = emit_jump(OpCode::OP_JUMP_IF_TRUE_PEEK, line);
                chunk().emit(OpCode::OP_POP, line);
                compile_expr(*node.right);
                patch_jump(short_jump, line);
                return;
            }
            compile_expr(*node.left);
            compile_expr(*node.right);
            switch (node.op) {
                case TokenKind::Plus: chunk().emit(OpCode::OP_ADD, line); break;
                case TokenKind::Minus: chunk().emit(OpCode::OP_SUB, line); break;
                case TokenKind::Star: chunk().emit(OpCode::OP_MUL, line); break;
                case TokenKind::Slash: chunk().emit(OpCode::OP_DIV, line); break;
                case TokenKind::Percent: chunk().emit(OpCode::OP_MOD, line); break;
                case TokenKind::Amp: chunk().emit(OpCode::OP_BIT_AND, line); break;
                case TokenKind::Pipe: chunk().emit(OpCode::OP_BIT_OR, line); break;
                case TokenKind::Caret: chunk().emit(OpCode::OP_BIT_XOR, line); break;
                case TokenKind::ShiftLeft: chunk().emit(OpCode::OP_SHL, line); break;
                case TokenKind::ShiftRight: chunk().emit(OpCode::OP_SHR, line); break;
                case TokenKind::EqEq: chunk().emit(OpCode::OP_EQ, line); break;
                case TokenKind::BangEq: chunk().emit(OpCode::OP_NEQ, line); break;
                case TokenKind::Less: chunk().emit(OpCode::OP_LT, line); break;
                case TokenKind::LessEq: chunk().emit(OpCode::OP_LE, line); break;
                case TokenKind::Greater: chunk().emit(OpCode::OP_GT, line); break;
                case TokenKind::GreaterEq: chunk().emit(OpCode::OP_GE, line); break;
                default:
                    throw FirePotError("compiler", line, 0, "unexpected binary operator");
            }
        } else if constexpr (std::is_same_v<T, CallExpr>) {
            compile_expr(*node.callee);
            if (node.args.size() > 255) {
                throw FirePotError("compiler", line, 0, "cannot pass more than 255 arguments");
            }
            for (const auto& arg : node.args) {
                compile_expr(*arg);
            }
            chunk().emit(OpCode::OP_CALL, line);
            chunk().emit_u8(static_cast<uint8_t>(node.args.size()), line);
        } else if constexpr (std::is_same_v<T, ListExpr>) {
            for (const auto& elem : node.elements) {
                compile_expr(*elem);
            }
            chunk().emit(OpCode::OP_BUILD_LIST, line);
            chunk().emit_u16(static_cast<uint16_t>(node.elements.size()), line);
        } else if constexpr (std::is_same_v<T, IndexExpr>) {
            compile_expr(*node.object);
            compile_expr(*node.index);
            chunk().emit(OpCode::OP_GET_INDEX, line);
        } else if constexpr (std::is_same_v<T, FieldExpr>) {
            compile_expr(*node.object);
            uint16_t fidx = chunk().add_constant(Value::make_string(node.field));
            chunk().emit(OpCode::OP_GET_FIELD, line);
            chunk().emit_u16(fidx, line);
        } else if constexpr (std::is_same_v<T, RecordInitExpr>) {
            // Load record type
            int slot = resolve_local(node.type_name);
            if (slot >= 0) {
                chunk().emit(OpCode::OP_GET_LOCAL, line);
                chunk().emit_u16(static_cast<uint16_t>(slot), line);
            } else {
                uint16_t idx = chunk().add_constant(Value::make_string(node.type_name));
                chunk().emit(OpCode::OP_GET_GLOBAL, line);
                chunk().emit_u16(idx, line);
            }
            for (const auto& [fname, fexpr] : node.fields) {
                uint16_t fidx = chunk().add_constant(Value::make_string(fname));
                chunk().emit(OpCode::OP_CONST, line);
                chunk().emit_u16(fidx, line);
                compile_expr(*fexpr);
            }
            chunk().emit(OpCode::OP_NEW_RECORD_NAMED, line);
            chunk().emit_u16(static_cast<uint16_t>(node.fields.size()), line);
        } else if constexpr (std::is_same_v<T, AssignExpr>) {
            if (const auto* id = std::get_if<IdentExpr>(&node.target->node)) {
                int slot = resolve_local(id->name);
                if (slot >= 0) {
                    if (current().locals[static_cast<size_t>(slot)].is_const) {
                        throw FirePotError("compiler", line, 0, "cannot reassign const '" + id->name + "'");
                    }
                    if (node.op != TokenKind::Eq) {
                        chunk().emit(OpCode::OP_GET_LOCAL, line);
                        chunk().emit_u16(static_cast<uint16_t>(slot), line);
                        compile_expr(*node.value);
                        emit_compound_op(node.op, line);
                    } else {
                        compile_expr(*node.value);
                    }
                    chunk().emit(OpCode::OP_SET_LOCAL, line);
                    chunk().emit_u16(static_cast<uint16_t>(slot), line);
                } else {
                    uint16_t gidx = chunk().add_constant(Value::make_string(id->name));
                    if (node.op != TokenKind::Eq) {
                        chunk().emit(OpCode::OP_GET_GLOBAL, line);
                        chunk().emit_u16(gidx, line);
                        compile_expr(*node.value);
                        emit_compound_op(node.op, line);
                    } else {
                        compile_expr(*node.value);
                    }
                    chunk().emit(OpCode::OP_SET_GLOBAL, line);
                    chunk().emit_u16(gidx, line);
                }
            } else if (const auto* fld = std::get_if<FieldExpr>(&node.target->node)) {
                uint16_t fidx = chunk().add_constant(Value::make_string(fld->field));
                compile_expr(*fld->object);
                if (node.op != TokenKind::Eq) {
                    chunk().emit(OpCode::OP_DUP, line);
                    chunk().emit(OpCode::OP_GET_FIELD, line);
                    chunk().emit_u16(fidx, line);
                    compile_expr(*node.value);
                    emit_compound_op(node.op, line);
                } else {
                    compile_expr(*node.value);
                }
                chunk().emit(OpCode::OP_SET_FIELD, line);
                chunk().emit_u16(fidx, line);
            } else if (const auto* idx_e = std::get_if<IndexExpr>(&node.target->node)) {
                if (node.op == TokenKind::Eq) {
                    compile_expr(*idx_e->object);
                    compile_expr(*idx_e->index);
                    compile_expr(*node.value);
                    chunk().emit(OpCode::OP_SET_INDEX, line);
                } else {
                    compile_expr(*idx_e->object);
                    compile_expr(*idx_e->index);
                    compile_expr(*idx_e->object);
                    compile_expr(*idx_e->index);
                    chunk().emit(OpCode::OP_GET_INDEX, line);
                    compile_expr(*node.value);
                    emit_compound_op(node.op, line);
                    chunk().emit(OpCode::OP_SET_INDEX, line);
                }
            } else {
                throw FirePotError("compiler", line, 0, "invalid assignment target");
            }
        }
    }, expr.node);
}

} // namespace firepot
