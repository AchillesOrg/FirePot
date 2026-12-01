#pragma once

#include "value.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace firepot {

enum class OpCode : uint8_t {
    OP_CONST,             // u16 const_idx
    OP_NIL,
    OP_TRUE,
    OP_FALSE,
    OP_POP,
    OP_DUP,

    OP_GET_LOCAL,         // u16 slot
    OP_SET_LOCAL,         // u16 slot
    OP_DEF_GLOBAL,        // u16 name_const_idx, u8 is_const
    OP_GET_GLOBAL,        // u16 name_const_idx
    OP_SET_GLOBAL,        // u16 name_const_idx

    OP_ADD,
    OP_SUB,
    OP_MUL,
    OP_DIV,
    OP_MOD,
    OP_NEG,

    OP_BIT_AND,
    OP_BIT_OR,
    OP_BIT_XOR,
    OP_BIT_NOT,
    OP_SHL,
    OP_SHR,

    OP_EQ,
    OP_NEQ,
    OP_LT,
    OP_LE,
    OP_GT,
    OP_GE,
    OP_NOT,

    OP_JUMP,              // u16 target_offset
    OP_JUMP_IF_FALSE,     // u16 target_offset (pops condition)
    OP_JUMP_IF_FALSE_PEEK,// u16 target_offset (keeps condition on stack)
    OP_JUMP_IF_TRUE_PEEK, // u16 target_offset (keeps condition on stack)

    OP_CALL,              // u8 argc
    OP_RETURN,

    OP_BUILD_LIST,        // u16 count
    OP_LEN,
    OP_GET_INDEX,
    OP_SET_INDEX,

    OP_NEW_RECORD_NAMED,  // u16 field_count (stack: RecordType, name1, val1, ...)
    OP_GET_FIELD,         // u16 name_const_idx
    OP_SET_FIELD          // u16 name_const_idx
};

struct Chunk {
    std::vector<uint8_t> code;
    std::vector<int> lines;
    std::vector<Value> constants;

    size_t emit(OpCode op, int line);
    size_t emit_u8(uint8_t byte, int line);
    size_t emit_u16(uint16_t val, int line);
    void patch_u16(size_t offset, uint16_t val);
    uint16_t add_constant(Value val);

    uint16_t read_u16(size_t offset) const;
};

struct ProcObj {
    std::string name;
    std::vector<std::string> params;
    Chunk chunk;
};

struct CompiledProgram {
    std::shared_ptr<ProcObj> main_proc;
    std::vector<std::shared_ptr<ProcObj>> procs;
};

const char* opcode_name(OpCode op);
int opcode_stack_effect(OpCode op, uint16_t operand = 0);
size_t opcode_size(OpCode op);
std::string disassemble_chunk(const Chunk& chunk, const std::string& name);
std::string disassemble_program(const CompiledProgram& prog);

} // namespace firepot
