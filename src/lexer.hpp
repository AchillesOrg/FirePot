#pragma once

#include "token.hpp"

#include <string>
#include <vector>

namespace firepot {

class Lexer {
public:
    explicit Lexer(std::string source);
    std::vector<Token> tokenize();

private:
    char peek(size_t offset = 0) const;
    char advance();
    bool is_at_end() const;
    void skip_whitespace_and_comments();
    Token scan_token();
    Token scan_number(int start_line, int start_col);
    Token scan_string(int start_line, int start_col);
    Token scan_ident(int start_line, int start_col);

    std::string source_;
    size_t pos_ = 0;
    int line_ = 1;
    int column_ = 1;
};

} // namespace firepot
