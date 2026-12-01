#include "parser.hpp"
#include "error.hpp"

namespace firepot {

namespace {

template <typename T>
ExprPtr make_expr(int line, int col, T&& node) {
    auto e = std::make_unique<Expr>();
    e->line = line;
    e->column = col;
    e->node = std::forward<T>(node);
    return e;
}

template <typename T>
StmtPtr make_stmt(int line, int col, T&& node) {
    auto s = std::make_unique<Stmt>();
    s->line = line;
    s->column = col;
    s->node = std::forward<T>(node);
    return s;
}

bool is_assign_op(TokenKind k) {
    switch (k) {
        case TokenKind::Eq:
        case TokenKind::PlusEq:
        case TokenKind::MinusEq:
        case TokenKind::StarEq:
        case TokenKind::SlashEq:
        case TokenKind::AmpEq:
        case TokenKind::PipeEq:
        case TokenKind::CaretEq:
        case TokenKind::ShlEq:
        case TokenKind::ShrEq:
            return true;
        default:
            return false;
    }
}

} // namespace

Parser::Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

const Token& Parser::peek(size_t offset) const {
    if (pos_ + offset >= tokens_.size()) return tokens_.back();
    return tokens_[pos_ + offset];
}

const Token& Parser::previous() const {
    return tokens_[pos_ - 1];
}

bool Parser::is_at_end() const {
    return peek().kind == TokenKind::Eof;
}

const Token& Parser::advance() {
    if (!is_at_end()) ++pos_;
    return previous();
}

bool Parser::check(TokenKind kind) const {
    return peek().kind == kind;
}

bool Parser::match(TokenKind kind) {
    if (check(kind)) {
        advance();
        return true;
    }
    return false;
}

const Token& Parser::expect(TokenKind kind, const std::string& msg) {
    if (check(kind)) return advance();
    const Token& t = peek();
    throw FirePotError("parser", t.line, t.column, msg + " (got '" + t.lexeme + "')");
}

void Parser::skip_semicolons() {
    while (match(TokenKind::Semicolon)) {}
}

AstProgram Parser::parse() {
    AstProgram prog;
    skip_semicolons();
    while (!is_at_end()) {
        prog.statements.push_back(parse_statement());
        skip_semicolons();
    }
    return prog;
}

StmtPtr Parser::parse_statement() {
    if (match(TokenKind::KwVar)) return parse_var_decl(false);
    if (match(TokenKind::KwConst)) return parse_var_decl(true);
    if (match(TokenKind::KwProc)) return parse_proc_decl();
    if (match(TokenKind::KwRecord)) return parse_record_decl();
    if (match(TokenKind::KwIf)) return parse_if_stmt();
    if (match(TokenKind::KwWhile)) return parse_while_stmt();
    if (match(TokenKind::KwFor)) return parse_for_stmt();
    if (match(TokenKind::KwBreak)) {
        const Token& t = previous();
        return make_stmt(t.line, t.column, BreakStmt{});
    }
    if (match(TokenKind::KwContinue)) {
        const Token& t = previous();
        return make_stmt(t.line, t.column, ContinueStmt{});
    }
    if (match(TokenKind::KwReturn)) return parse_return_stmt();
    if (check(TokenKind::LBrace)) return parse_block_stmt();

    const Token& start = peek();
    ExprPtr expr = parse_expression();
    return make_stmt(start.line, start.column, ExprStmt{std::move(expr)});
}

StmtPtr Parser::parse_var_decl(bool is_const) {
    const Token& kw = previous();
    const Token& name = expect(TokenKind::Ident, is_const ? "expected constant name" : "expected variable name");
    ExprPtr init;
    if (match(TokenKind::Eq)) {
        init = parse_expression();
    } else if (is_const) {
        throw FirePotError("parser", name.line, name.column, "const '" + name.lexeme + "' must have an initializer");
    }
    return make_stmt(kw.line, kw.column, VarStmt{name.lexeme, is_const, std::move(init)});
}

StmtPtr Parser::parse_proc_decl() {
    const Token& kw = previous();
    const Token& name = expect(TokenKind::Ident, "expected procedure name");
    expect(TokenKind::LParen, "expected '(' after procedure name");
    std::vector<std::string> params;
    if (!check(TokenKind::RParen)) {
        do {
            const Token& p = expect(TokenKind::Ident, "expected parameter name");
            params.push_back(p.lexeme);
        } while (match(TokenKind::Comma));
    }
    expect(TokenKind::RParen, "expected ')' after parameters");
    expect(TokenKind::LBrace, "expected '{' before procedure body");
    std::vector<StmtPtr> body;
    skip_semicolons();
    while (!check(TokenKind::RBrace) && !is_at_end()) {
        body.push_back(parse_statement());
        skip_semicolons();
    }
    expect(TokenKind::RBrace, "expected '}' after procedure body");
    return make_stmt(kw.line, kw.column, ProcStmt{name.lexeme, std::move(params), std::move(body)});
}

StmtPtr Parser::parse_record_decl() {
    const Token& kw = previous();
    const Token& name = expect(TokenKind::Ident, "expected record name");
    expect(TokenKind::LBrace, "expected '{' after record name");
    std::vector<std::string> fields;
    if (!check(TokenKind::RBrace)) {
        do {
            if (check(TokenKind::RBrace)) break; // allow trailing comma
            const Token& f = expect(TokenKind::Ident, "expected field name");
            fields.push_back(f.lexeme);
        } while (match(TokenKind::Comma));
    }
    expect(TokenKind::RBrace, "expected '}' after record fields");
    return make_stmt(kw.line, kw.column, RecordStmt{name.lexeme, std::move(fields)});
}

StmtPtr Parser::parse_if_stmt() {
    const Token& kw = previous();
    bool prev_allow = allow_record_init_;
    allow_record_init_ = false;
    ExprPtr cond = parse_expression();
    allow_record_init_ = prev_allow;

    StmtPtr then_branch = parse_block_stmt();
    StmtPtr else_branch;
    if (match(TokenKind::KwElse)) {
        if (match(TokenKind::KwIf)) {
            else_branch = parse_if_stmt();
        } else {
            else_branch = parse_block_stmt();
        }
    }
    return make_stmt(kw.line, kw.column, IfStmt{std::move(cond), std::move(then_branch), std::move(else_branch)});
}

StmtPtr Parser::parse_while_stmt() {
    const Token& kw = previous();
    bool prev_allow = allow_record_init_;
    allow_record_init_ = false;
    ExprPtr cond = parse_expression();
    allow_record_init_ = prev_allow;

    StmtPtr body = parse_block_stmt();
    return make_stmt(kw.line, kw.column, WhileStmt{std::move(cond), std::move(body)});
}

StmtPtr Parser::parse_for_stmt() {
    const Token& kw = previous();
    const Token& var = expect(TokenKind::Ident, "expected loop variable name after 'for'");
    expect(TokenKind::KwIn, "expected 'in' after loop variable");

    bool prev_allow = allow_record_init_;
    allow_record_init_ = false;
    ExprPtr first = parse_expression();
    if (match(TokenKind::DotDot) || match(TokenKind::DotDotEq)) {
        bool inclusive = (previous().kind == TokenKind::DotDotEq);
        ExprPtr end = parse_expression();
        allow_record_init_ = prev_allow;
        StmtPtr body = parse_block_stmt();
        return make_stmt(kw.line, kw.column,
                         ForRangeStmt{var.lexeme, std::move(first), std::move(end), inclusive, std::move(body)});
    }
    allow_record_init_ = prev_allow;
    StmtPtr body = parse_block_stmt();
    return make_stmt(kw.line, kw.column, ForInStmt{var.lexeme, std::move(first), std::move(body)});
}

StmtPtr Parser::parse_return_stmt() {
    const Token& kw = previous();
    ExprPtr val;
    if (!check(TokenKind::RBrace) && !check(TokenKind::Semicolon) && !is_at_end() &&
        peek().line == kw.line) {
        val = parse_expression();
    }
    return make_stmt(kw.line, kw.column, ReturnStmt{std::move(val)});
}

StmtPtr Parser::parse_block_stmt() {
    const Token& brace = expect(TokenKind::LBrace, "expected '{'");
    std::vector<StmtPtr> stmts;
    skip_semicolons();
    while (!check(TokenKind::RBrace) && !is_at_end()) {
        stmts.push_back(parse_statement());
        skip_semicolons();
    }
    expect(TokenKind::RBrace, "expected '}'");
    return make_stmt(brace.line, brace.column, BlockStmt{std::move(stmts)});
}

ExprPtr Parser::parse_expression() {
    return parse_assignment();
}

ExprPtr Parser::parse_assignment() {
    ExprPtr left = parse_logic_or();
    if (is_assign_op(peek().kind)) {
        const Token& op = advance();
        ExprPtr value = parse_assignment();
        if (!std::holds_alternative<IdentExpr>(left->node) &&
            !std::holds_alternative<IndexExpr>(left->node) &&
            !std::holds_alternative<FieldExpr>(left->node)) {
            throw FirePotError("parser", op.line, op.column, "invalid assignment target");
        }
        return make_expr(op.line, op.column, AssignExpr{std::move(left), op.kind, std::move(value)});
    }
    return left;
}

ExprPtr Parser::parse_logic_or() {
    ExprPtr left = parse_logic_and();
    while (match(TokenKind::OrOr)) {
        const Token& op = previous();
        ExprPtr right = parse_logic_and();
        left = make_expr(op.line, op.column, BinaryExpr{op.kind, std::move(left), std::move(right)});
    }
    return left;
}

ExprPtr Parser::parse_logic_and() {
    ExprPtr left = parse_bit_or();
    while (match(TokenKind::AndAnd)) {
        const Token& op = previous();
        ExprPtr right = parse_bit_or();
        left = make_expr(op.line, op.column, BinaryExpr{op.kind, std::move(left), std::move(right)});
    }
    return left;
}

ExprPtr Parser::parse_bit_or() {
    ExprPtr left = parse_bit_xor();
    while (match(TokenKind::Pipe)) {
        const Token& op = previous();
        ExprPtr right = parse_bit_xor();
        left = make_expr(op.line, op.column, BinaryExpr{op.kind, std::move(left), std::move(right)});
    }
    return left;
}

ExprPtr Parser::parse_bit_xor() {
    ExprPtr left = parse_bit_and();
    while (match(TokenKind::Caret)) {
        const Token& op = previous();
        ExprPtr right = parse_bit_and();
        left = make_expr(op.line, op.column, BinaryExpr{op.kind, std::move(left), std::move(right)});
    }
    return left;
}

ExprPtr Parser::parse_bit_and() {
    ExprPtr left = parse_equality();
    while (match(TokenKind::Amp)) {
        const Token& op = previous();
        ExprPtr right = parse_equality();
        left = make_expr(op.line, op.column, BinaryExpr{op.kind, std::move(left), std::move(right)});
    }
    return left;
}

ExprPtr Parser::parse_equality() {
    ExprPtr left = parse_comparison();
    while (match(TokenKind::EqEq) || match(TokenKind::BangEq)) {
        const Token& op = previous();
        ExprPtr right = parse_comparison();
        left = make_expr(op.line, op.column, BinaryExpr{op.kind, std::move(left), std::move(right)});
    }
    return left;
}

ExprPtr Parser::parse_comparison() {
    ExprPtr left = parse_shift();
    while (match(TokenKind::Less) || match(TokenKind::LessEq) ||
           match(TokenKind::Greater) || match(TokenKind::GreaterEq)) {
        const Token& op = previous();
        ExprPtr right = parse_shift();
        left = make_expr(op.line, op.column, BinaryExpr{op.kind, std::move(left), std::move(right)});
    }
    return left;
}

ExprPtr Parser::parse_shift() {
    ExprPtr left = parse_term();
    while (match(TokenKind::ShiftLeft) || match(TokenKind::ShiftRight)) {
        const Token& op = previous();
        ExprPtr right = parse_term();
        left = make_expr(op.line, op.column, BinaryExpr{op.kind, std::move(left), std::move(right)});
    }
    return left;
}

ExprPtr Parser::parse_term() {
    ExprPtr left = parse_factor();
    while (match(TokenKind::Plus) || match(TokenKind::Minus)) {
        const Token& op = previous();
        ExprPtr right = parse_factor();
        left = make_expr(op.line, op.column, BinaryExpr{op.kind, std::move(left), std::move(right)});
    }
    return left;
}

ExprPtr Parser::parse_factor() {
    ExprPtr left = parse_unary();
    while (match(TokenKind::Star) || match(TokenKind::Slash) || match(TokenKind::Percent)) {
        const Token& op = previous();
        ExprPtr right = parse_unary();
        left = make_expr(op.line, op.column, BinaryExpr{op.kind, std::move(left), std::move(right)});
    }
    return left;
}

ExprPtr Parser::parse_unary() {
    if (match(TokenKind::Minus) || match(TokenKind::Bang) || match(TokenKind::Tilde)) {
        const Token& op = previous();
        ExprPtr operand = parse_unary();
        return make_expr(op.line, op.column, UnaryExpr{op.kind, std::move(operand)});
    }
    return parse_postfix();
}

ExprPtr Parser::parse_postfix() {
    ExprPtr expr = parse_primary();
    while (true) {
        if (match(TokenKind::LParen)) {
            const Token& lp = previous();
            std::vector<ExprPtr> args;
            bool prev_allow = allow_record_init_;
            allow_record_init_ = true;
            if (!check(TokenKind::RParen)) {
                do {
                    args.push_back(parse_expression());
                } while (match(TokenKind::Comma));
            }
            allow_record_init_ = prev_allow;
            expect(TokenKind::RParen, "expected ')' after arguments");
            expr = make_expr(lp.line, lp.column, CallExpr{std::move(expr), std::move(args)});
        } else if (match(TokenKind::LBracket)) {
            const Token& lb = previous();
            bool prev_allow = allow_record_init_;
            allow_record_init_ = true;
            ExprPtr idx = parse_expression();
            allow_record_init_ = prev_allow;
            expect(TokenKind::RBracket, "expected ']' after index");
            expr = make_expr(lb.line, lb.column, IndexExpr{std::move(expr), std::move(idx)});
        } else if (match(TokenKind::Dot)) {
            const Token& dot = previous();
            const Token& field = expect(TokenKind::Ident, "expected field name after '.'");
            expr = make_expr(dot.line, dot.column, FieldExpr{std::move(expr), field.lexeme});
        } else {
            break;
        }
    }
    return expr;
}

bool Parser::is_record_init_ahead() const {
    if (!allow_record_init_) return false;
    if (peek(0).kind != TokenKind::LBrace) return false;
    if (peek(1).kind == TokenKind::RBrace) return true;
    if (peek(1).kind == TokenKind::Ident && peek(2).kind == TokenKind::Colon) return true;
    return false;
}

ExprPtr Parser::parse_primary() {
    const Token& t = peek();
    if (match(TokenKind::KwNil)) {
        return make_expr(t.line, t.column, NilExpr{});
    }
    if (match(TokenKind::KwTrue)) {
        return make_expr(t.line, t.column, BoolExpr{true});
    }
    if (match(TokenKind::KwFalse)) {
        return make_expr(t.line, t.column, BoolExpr{false});
    }
    if (match(TokenKind::Int)) {
        return make_expr(t.line, t.column, IntExpr{t.int_val, t.lexeme});
    }
    if (match(TokenKind::Float)) {
        return make_expr(t.line, t.column, FloatExpr{t.float_val});
    }
    if (match(TokenKind::String)) {
        return make_expr(t.line, t.column, StringExpr{t.lexeme});
    }
    if (match(TokenKind::Ident)) {
        std::string name = t.lexeme;
        if (is_record_init_ahead()) {
            advance(); // '{'
            std::vector<std::pair<std::string, ExprPtr>> fields;
            bool prev_allow = allow_record_init_;
            allow_record_init_ = true;
            if (!check(TokenKind::RBrace)) {
                do {
                    if (check(TokenKind::RBrace)) break;
                    const Token& fname = expect(TokenKind::Ident, "expected field name in record literal");
                    expect(TokenKind::Colon, "expected ':' after field name");
                    ExprPtr fval = parse_expression();
                    fields.emplace_back(fname.lexeme, std::move(fval));
                } while (match(TokenKind::Comma));
            }
            allow_record_init_ = prev_allow;
            expect(TokenKind::RBrace, "expected '}' after record literal");
            return make_expr(t.line, t.column, RecordInitExpr{std::move(name), std::move(fields)});
        }
        return make_expr(t.line, t.column, IdentExpr{std::move(name)});
    }
    if (match(TokenKind::LParen)) {
        bool prev_allow = allow_record_init_;
        allow_record_init_ = true;
        ExprPtr inner = parse_expression();
        allow_record_init_ = prev_allow;
        expect(TokenKind::RParen, "expected ')' after expression");
        return inner;
    }
    if (match(TokenKind::LBracket)) {
        std::vector<ExprPtr> elems;
        bool prev_allow = allow_record_init_;
        allow_record_init_ = true;
        if (!check(TokenKind::RBracket)) {
            do {
                if (check(TokenKind::RBracket)) break;
                elems.push_back(parse_expression());
            } while (match(TokenKind::Comma));
        }
        allow_record_init_ = prev_allow;
        expect(TokenKind::RBracket, "expected ']' after list literal");
        return make_expr(t.line, t.column, ListExpr{std::move(elems)});
    }

    throw FirePotError("parser", t.line, t.column, "expected expression, got '" + t.lexeme + "'");
}

} // namespace firepot
