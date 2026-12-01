#pragma once

#include <cstdint>
#include <string>

namespace firepot {

enum class TokenKind {
    // Literals & Identifiers
    Ident,
    Int,
    Float,
    String,

    // Keywords
    KwProc,
    KwVar,
    KwConst,
    KwRecord,
    KwIf,
    KwElse,
    KwWhile,
    KwFor,
    KwIn,
    KwBreak,
    KwContinue,
    KwReturn,
    KwTrue,
    KwFalse,
    KwNil,

    // Operators
    Plus,        // +
    Minus,       // -
    Star,        // *
    Slash,       // /
    Percent,     // %
    Amp,         // &
    Pipe,        // |
    Caret,       // ^
    Tilde,       // ~
    ShiftLeft,   // <<
    ShiftRight,  // >>
    Bang,        // !
    AndAnd,      // &&
    OrOr,        // ||
    EqEq,        // ==
    BangEq,      // !=
    Less,        // <
    LessEq,      // <=
    Greater,     // >
    GreaterEq,   // >=

    // Assignment
    Eq,          // =
    PlusEq,      // +=
    MinusEq,     // -=
    StarEq,      // *=
    SlashEq,     // /=
    AmpEq,       // &=
    PipeEq,      // |=
    CaretEq,     // ^=
    ShlEq,       // <<=
    ShrEq,       // >>=

    // Punctuation
    LParen,      // (
    RParen,      // )
    LBrace,      // {
    RBrace,      // }
    LBracket,    // [
    RBracket,    // ]
    Comma,       // ,
    Colon,       // :
    Semicolon,   // ;
    Dot,         // .
    DotDot,      // ..
    DotDotEq,    // ..=

    Eof
};

struct Token {
    TokenKind kind = TokenKind::Eof;
    std::string lexeme;
    int64_t int_val = 0;
    double float_val = 0.0;
    int line = 1;
    int column = 1;
};

const char* token_kind_name(TokenKind kind);

} // namespace firepot
