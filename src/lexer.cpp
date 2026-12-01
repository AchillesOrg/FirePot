#include "lexer.hpp"
#include "error.hpp"

#include <cctype>
#include <cstdlib>
#include <unordered_map>

namespace firepot {

const char* token_kind_name(TokenKind kind) {
    switch (kind) {
        case TokenKind::Ident: return "Ident";
        case TokenKind::Int: return "Int";
        case TokenKind::Float: return "Float";
        case TokenKind::String: return "String";
        case TokenKind::KwProc: return "proc";
        case TokenKind::KwVar: return "var";
        case TokenKind::KwConst: return "const";
        case TokenKind::KwRecord: return "record";
        case TokenKind::KwIf: return "if";
        case TokenKind::KwElse: return "else";
        case TokenKind::KwWhile: return "while";
        case TokenKind::KwFor: return "for";
        case TokenKind::KwIn: return "in";
        case TokenKind::KwBreak: return "break";
        case TokenKind::KwContinue: return "continue";
        case TokenKind::KwReturn: return "return";
        case TokenKind::KwTrue: return "true";
        case TokenKind::KwFalse: return "false";
        case TokenKind::KwNil: return "nil";
        case TokenKind::Plus: return "+";
        case TokenKind::Minus: return "-";
        case TokenKind::Star: return "*";
        case TokenKind::Slash: return "/";
        case TokenKind::Percent: return "%";
        case TokenKind::Amp: return "&";
        case TokenKind::Pipe: return "|";
        case TokenKind::Caret: return "^";
        case TokenKind::Tilde: return "~";
        case TokenKind::ShiftLeft: return "<<";
        case TokenKind::ShiftRight: return ">>";
        case TokenKind::Bang: return "!";
        case TokenKind::AndAnd: return "&&";
        case TokenKind::OrOr: return "||";
        case TokenKind::EqEq: return "==";
        case TokenKind::BangEq: return "!=";
        case TokenKind::Less: return "<";
        case TokenKind::LessEq: return "<=";
        case TokenKind::Greater: return ">";
        case TokenKind::GreaterEq: return ">=";
        case TokenKind::Eq: return "=";
        case TokenKind::PlusEq: return "+=";
        case TokenKind::MinusEq: return "-=";
        case TokenKind::StarEq: return "*=";
        case TokenKind::SlashEq: return "/=";
        case TokenKind::AmpEq: return "&=";
        case TokenKind::PipeEq: return "|=";
        case TokenKind::CaretEq: return "^=";
        case TokenKind::ShlEq: return "<<=";
        case TokenKind::ShrEq: return ">>=";
        case TokenKind::LParen: return "(";
        case TokenKind::RParen: return ")";
        case TokenKind::LBrace: return "{";
        case TokenKind::RBrace: return "}";
        case TokenKind::LBracket: return "[";
        case TokenKind::RBracket: return "]";
        case TokenKind::Comma: return ",";
        case TokenKind::Colon: return ":";
        case TokenKind::Semicolon: return ";";
        case TokenKind::Dot: return ".";
        case TokenKind::DotDot: return "..";
        case TokenKind::DotDotEq: return "..=";
        case TokenKind::Eof: return "EOF";
    }
    return "?";
}

Lexer::Lexer(std::string source) : source_(std::move(source)) {}

bool Lexer::is_at_end() const {
    return pos_ >= source_.size();
}

char Lexer::peek(size_t offset) const {
    if (pos_ + offset >= source_.size()) return '\0';
    return source_[pos_ + offset];
}

char Lexer::advance() {
    char c = source_[pos_++];
    if (c == '\n') {
        ++line_;
        column_ = 1;
    } else {
        ++column_;
    }
    return c;
}

void Lexer::skip_whitespace_and_comments() {
    while (!is_at_end()) {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance();
        } else if (c == '/' && peek(1) == '/') {
            while (!is_at_end() && peek() != '\n') advance();
        } else if (c == '/' && peek(1) == '*') {
            int start_line = line_;
            int start_col = column_;
            advance();
            advance();
            bool closed = false;
            while (!is_at_end()) {
                if (peek() == '*' && peek(1) == '/') {
                    advance();
                    advance();
                    closed = true;
                    break;
                }
                advance();
            }
            if (!closed) {
                throw FirePotError("lexer", start_line, start_col, "unterminated block comment");
            }
        } else if (c == '#' && line_ == 1 && column_ == 1 && peek(1) == '!') {
            // Shebang line
            while (!is_at_end() && peek() != '\n') advance();
        } else {
            break;
        }
    }
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;
    while (true) {
        skip_whitespace_and_comments();
        if (is_at_end()) {
            Token eof;
            eof.kind = TokenKind::Eof;
            eof.line = line_;
            eof.column = column_;
            tokens.push_back(eof);
            break;
        }
        tokens.push_back(scan_token());
    }
    return tokens;
}

Token Lexer::scan_number(int start_line, int start_col) {
    Token tok;
    tok.line = start_line;
    tok.column = start_col;

    // Hex: 0x... or 0X...
    if (peek() == '0' && (peek(1) == 'x' || peek(1) == 'X')) {
        std::string raw;
        raw.push_back(advance());
        raw.push_back(advance());
        std::string digits;
        while (!is_at_end()) {
            char c = peek();
            if (std::isxdigit(static_cast<unsigned char>(c))) {
                raw.push_back(advance());
                digits.push_back(c);
            } else if (c == '_') {
                raw.push_back(advance());
            } else {
                break;
            }
        }
        if (digits.empty()) {
            throw FirePotError("lexer", start_line, start_col, "invalid hex literal '" + raw + "'");
        }
        uint64_t val = 0;
        for (char d : digits) {
            val <<= 4;
            if (d >= '0' && d <= '9') val |= static_cast<uint64_t>(d - '0');
            else if (d >= 'a' && d <= 'f') val |= static_cast<uint64_t>(10 + (d - 'a'));
            else val |= static_cast<uint64_t>(10 + (d - 'A'));
        }
        tok.kind = TokenKind::Int;
        tok.lexeme = raw;
        tok.int_val = static_cast<int64_t>(val);
        return tok;
    }

    // Binary: 0b... or 0B...
    if (peek() == '0' && (peek(1) == 'b' || peek(1) == 'B')) {
        std::string raw;
        raw.push_back(advance());
        raw.push_back(advance());
        std::string digits;
        while (!is_at_end()) {
            char c = peek();
            if (c == '0' || c == '1') {
                raw.push_back(advance());
                digits.push_back(c);
            } else if (c == '_') {
                raw.push_back(advance());
            } else {
                break;
            }
        }
        if (digits.empty()) {
            throw FirePotError("lexer", start_line, start_col, "invalid binary literal '" + raw + "'");
        }
        uint64_t val = 0;
        for (char d : digits) {
            val = (val << 1) | static_cast<uint64_t>(d - '0');
        }
        tok.kind = TokenKind::Int;
        tok.lexeme = raw;
        tok.int_val = static_cast<int64_t>(val);
        return tok;
    }

    // Decimal integer or float
    std::string raw;
    std::string clean;
    bool is_float = false;
    while (!is_at_end()) {
        char c = peek();
        if (std::isdigit(static_cast<unsigned char>(c))) {
            raw.push_back(advance());
            clean.push_back(c);
        } else if (c == '_') {
            raw.push_back(advance());
        } else {
            break;
        }
    }

    if (peek() == '.' && std::isdigit(static_cast<unsigned char>(peek(1)))) {
        is_float = true;
        raw.push_back(advance());
        clean.push_back('.');
        while (!is_at_end()) {
            char c = peek();
            if (std::isdigit(static_cast<unsigned char>(c))) {
                raw.push_back(advance());
                clean.push_back(c);
            } else if (c == '_') {
                raw.push_back(advance());
            } else {
                break;
            }
        }
    }

    tok.lexeme = raw;
    if (is_float) {
        tok.kind = TokenKind::Float;
        tok.float_val = std::strtod(clean.c_str(), nullptr);
    } else {
        tok.kind = TokenKind::Int;
        tok.int_val = std::strtoll(clean.c_str(), nullptr, 10);
    }
    return tok;
}

Token Lexer::scan_string(int start_line, int start_col) {
    advance(); // opening '"'
    std::string out;
    while (!is_at_end() && peek() != '"') {
        char c = advance();
        if (c == '\\') {
            if (is_at_end()) {
                throw FirePotError("lexer", start_line, start_col, "unterminated string escape");
            }
            char esc = advance();
            switch (esc) {
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case '\\': out.push_back('\\'); break;
                case '"': out.push_back('"'); break;
                case '0': out.push_back('\0'); break;
                case 'x': {
                    if (is_at_end() || !std::isxdigit(static_cast<unsigned char>(peek())) ||
                        !std::isxdigit(static_cast<unsigned char>(peek(1)))) {
                        throw FirePotError("lexer", line_, column_, "invalid \\xNN escape sequence");
                    }
                    char h1 = advance();
                    char h2 = advance();
                    auto hex_val = [](char ch) -> int {
                        if (ch >= '0' && ch <= '9') return ch - '0';
                        if (ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
                        return 10 + (ch - 'A');
                    };
                    out.push_back(static_cast<char>((hex_val(h1) << 4) | hex_val(h2)));
                    break;
                }
                default:
                    throw FirePotError("lexer", line_, column_, std::string("unknown escape '\\") + esc + "'");
            }
        } else {
            out.push_back(c);
        }
    }
    if (is_at_end()) {
        throw FirePotError("lexer", start_line, start_col, "unterminated string literal");
    }
    advance(); // closing '"'
    Token tok;
    tok.kind = TokenKind::String;
    tok.lexeme = std::move(out);
    tok.line = start_line;
    tok.column = start_col;
    return tok;
}

Token Lexer::scan_ident(int start_line, int start_col) {
    std::string text;
    while (!is_at_end()) {
        char c = peek();
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') {
            text.push_back(advance());
        } else {
            break;
        }
    }

    static const std::unordered_map<std::string, TokenKind> keywords = {
        {"proc", TokenKind::KwProc},
        {"var", TokenKind::KwVar},
        {"const", TokenKind::KwConst},
        {"record", TokenKind::KwRecord},
        {"if", TokenKind::KwIf},
        {"else", TokenKind::KwElse},
        {"while", TokenKind::KwWhile},
        {"for", TokenKind::KwFor},
        {"in", TokenKind::KwIn},
        {"break", TokenKind::KwBreak},
        {"continue", TokenKind::KwContinue},
        {"return", TokenKind::KwReturn},
        {"true", TokenKind::KwTrue},
        {"false", TokenKind::KwFalse},
        {"nil", TokenKind::KwNil},
    };

    Token tok;
    tok.line = start_line;
    tok.column = start_col;
    auto it = keywords.find(text);
    tok.kind = (it != keywords.end()) ? it->second : TokenKind::Ident;
    tok.lexeme = std::move(text);
    return tok;
}

Token Lexer::scan_token() {
    int start_line = line_;
    int start_col = column_;
    char c = peek();

    if (std::isdigit(static_cast<unsigned char>(c))) {
        return scan_number(start_line, start_col);
    }
    if (c == '"') {
        return scan_string(start_line, start_col);
    }
    if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
        return scan_ident(start_line, start_col);
    }

    advance();
    auto make = [&](TokenKind k, std::string lex) {
        Token t;
        t.kind = k;
        t.lexeme = std::move(lex);
        t.line = start_line;
        t.column = start_col;
        return t;
    };

    switch (c) {
        case '(': return make(TokenKind::LParen, "(");
        case ')': return make(TokenKind::RParen, ")");
        case '{': return make(TokenKind::LBrace, "{");
        case '}': return make(TokenKind::RBrace, "}");
        case '[': return make(TokenKind::LBracket, "[");
        case ']': return make(TokenKind::RBracket, "]");
        case ',': return make(TokenKind::Comma, ",");
        case ':': return make(TokenKind::Colon, ":");
        case ';': return make(TokenKind::Semicolon, ";");
        case '~': return make(TokenKind::Tilde, "~");
        case '%': return make(TokenKind::Percent, "%");
        case '.':
            if (peek() == '.') {
                advance();
                if (peek() == '=') {
                    advance();
                    return make(TokenKind::DotDotEq, "..=");
                }
                return make(TokenKind::DotDot, "..");
            }
            return make(TokenKind::Dot, ".");
        case '+':
            if (peek() == '=') { advance(); return make(TokenKind::PlusEq, "+="); }
            return make(TokenKind::Plus, "+");
        case '-':
            if (peek() == '=') { advance(); return make(TokenKind::MinusEq, "-="); }
            return make(TokenKind::Minus, "-");
        case '*':
            if (peek() == '=') { advance(); return make(TokenKind::StarEq, "*="); }
            return make(TokenKind::Star, "*");
        case '/':
            if (peek() == '=') { advance(); return make(TokenKind::SlashEq, "/="); }
            return make(TokenKind::Slash, "/");
        case '&':
            if (peek() == '&') { advance(); return make(TokenKind::AndAnd, "&&"); }
            if (peek() == '=') { advance(); return make(TokenKind::AmpEq, "&="); }
            return make(TokenKind::Amp, "&");
        case '|':
            if (peek() == '|') { advance(); return make(TokenKind::OrOr, "||"); }
            if (peek() == '=') { advance(); return make(TokenKind::PipeEq, "|="); }
            return make(TokenKind::Pipe, "|");
        case '^':
            if (peek() == '=') { advance(); return make(TokenKind::CaretEq, "^="); }
            return make(TokenKind::Caret, "^");
        case '!':
            if (peek() == '=') { advance(); return make(TokenKind::BangEq, "!="); }
            return make(TokenKind::Bang, "!");
        case '=':
            if (peek() == '=') { advance(); return make(TokenKind::EqEq, "=="); }
            return make(TokenKind::Eq, "=");
        case '<':
            if (peek() == '<') {
                advance();
                if (peek() == '=') { advance(); return make(TokenKind::ShlEq, "<<="); }
                return make(TokenKind::ShiftLeft, "<<");
            }
            if (peek() == '=') { advance(); return make(TokenKind::LessEq, "<="); }
            return make(TokenKind::Less, "<");
        case '>':
            if (peek() == '>') {
                advance();
                if (peek() == '=') { advance(); return make(TokenKind::ShrEq, ">>="); }
                return make(TokenKind::ShiftRight, ">>");
            }
            if (peek() == '=') { advance(); return make(TokenKind::GreaterEq, ">="); }
            return make(TokenKind::Greater, ">");
        default:
            throw FirePotError("lexer", start_line, start_col, std::string("unexpected character '") + c + "'");
    }
}

} // namespace firepot
