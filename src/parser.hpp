#pragma once

#include "ast.hpp"
#include "token.hpp"

#include <vector>

namespace firepot {

class Parser {
public:
    explicit Parser(std::vector<Token> tokens);
    AstProgram parse();

private:
    const Token& peek(size_t offset = 0) const;
    const Token& previous() const;
    bool is_at_end() const;
    const Token& advance();
    bool check(TokenKind kind) const;
    bool match(TokenKind kind);
    const Token& expect(TokenKind kind, const std::string& msg);
    void skip_semicolons();

    StmtPtr parse_statement();
    StmtPtr parse_var_decl(bool is_const);
    StmtPtr parse_proc_decl();
    StmtPtr parse_record_decl();
    StmtPtr parse_if_stmt();
    StmtPtr parse_while_stmt();
    StmtPtr parse_for_stmt();
    StmtPtr parse_return_stmt();
    StmtPtr parse_block_stmt();

    ExprPtr parse_expression();
    ExprPtr parse_assignment();
    ExprPtr parse_logic_or();
    ExprPtr parse_logic_and();
    ExprPtr parse_bit_or();
    ExprPtr parse_bit_xor();
    ExprPtr parse_bit_and();
    ExprPtr parse_equality();
    ExprPtr parse_comparison();
    ExprPtr parse_shift();
    ExprPtr parse_term();
    ExprPtr parse_factor();
    ExprPtr parse_unary();
    ExprPtr parse_postfix();
    ExprPtr parse_primary();

    bool is_record_init_ahead() const;

    std::vector<Token> tokens_;
    size_t pos_ = 0;
    bool allow_record_init_ = true;
};

} // namespace firepot
