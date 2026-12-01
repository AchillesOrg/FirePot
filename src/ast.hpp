#pragma once

#include "token.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace firepot {

struct Expr;
struct Stmt;

using ExprPtr = std::unique_ptr<Expr>;
using StmtPtr = std::unique_ptr<Stmt>;

// --- Expressions ---

struct NilExpr {};
struct BoolExpr { bool value; };
struct IntExpr { int64_t value; std::string raw; };
struct FloatExpr { double value; };
struct StringExpr { std::string value; };
struct IdentExpr { std::string name; };

struct UnaryExpr {
    TokenKind op;
    ExprPtr operand;
};

struct BinaryExpr {
    TokenKind op;
    ExprPtr left;
    ExprPtr right;
};

struct CallExpr {
    ExprPtr callee;
    std::vector<ExprPtr> args;
};

struct ListExpr {
    std::vector<ExprPtr> elements;
};

struct IndexExpr {
    ExprPtr object;
    ExprPtr index;
};

struct FieldExpr {
    ExprPtr object;
    std::string field;
};

struct RecordInitExpr {
    std::string type_name;
    std::vector<std::pair<std::string, ExprPtr>> fields;
};

struct AssignExpr {
    ExprPtr target; // IdentExpr, IndexExpr, or FieldExpr
    TokenKind op;   // Eq, PlusEq, MinusEq, etc.
    ExprPtr value;
};

using ExprVariant = std::variant<
    NilExpr,
    BoolExpr,
    IntExpr,
    FloatExpr,
    StringExpr,
    IdentExpr,
    UnaryExpr,
    BinaryExpr,
    CallExpr,
    ListExpr,
    IndexExpr,
    FieldExpr,
    RecordInitExpr,
    AssignExpr
>;

struct Expr {
    int line = 1;
    int column = 1;
    ExprVariant node;
};

// --- Statements ---

struct ExprStmt {
    ExprPtr expr;
};

struct VarStmt {
    std::string name;
    bool is_const = false;
    ExprPtr initializer; // may be null for `var x`
};

struct BlockStmt {
    std::vector<StmtPtr> statements;
};

struct IfStmt {
    ExprPtr condition;
    StmtPtr then_branch;
    StmtPtr else_branch; // optional
};

struct WhileStmt {
    ExprPtr condition;
    StmtPtr body;
};

struct ForRangeStmt {
    std::string var_name;
    ExprPtr start;
    ExprPtr end;
    bool inclusive = false;
    StmtPtr body;
};

struct ForInStmt {
    std::string var_name;
    ExprPtr iterable;
    StmtPtr body;
};

struct BreakStmt {};
struct ContinueStmt {};

struct ReturnStmt {
    ExprPtr value; // optional
};

struct ProcStmt {
    std::string name;
    std::vector<std::string> params;
    std::vector<StmtPtr> body;
};

struct RecordStmt {
    std::string name;
    std::vector<std::string> fields;
};

using StmtVariant = std::variant<
    ExprStmt,
    VarStmt,
    BlockStmt,
    IfStmt,
    WhileStmt,
    ForRangeStmt,
    ForInStmt,
    BreakStmt,
    ContinueStmt,
    ReturnStmt,
    ProcStmt,
    RecordStmt
>;

struct Stmt {
    int line = 1;
    int column = 1;
    StmtVariant node;
};

struct AstProgram {
    std::vector<StmtPtr> statements;
};

} // namespace firepot
