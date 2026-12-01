#include "bytecode.hpp"

#include <iomanip>
#include <sstream>

namespace firepot {

size_t Chunk::emit(OpCode op, int line) {
    size_t offset = code.size();
    code.push_back(static_cast<uint8_t>(op));
    lines.push_back(line);
    return offset;
}

size_t Chunk::emit_u8(uint8_t byte, int line) {
    size_t offset = code.size();
    code.push_back(byte);
    lines.push_back(line);
    return offset;
}

size_t Chunk::emit_u16(uint16_t val, int line) {
    size_t offset = code.size();
    code.push_back(static_cast<uint8_t>((val >> 8) & 0xFF));
    code.push_back(static_cast<uint8_t>(val & 0xFF));
    lines.push_back(line);
    lines.push_back(line);
    return offset;
}

void Chunk::patch_u16(size_t offset, uint16_t val) {
    code[offset] = static_cast<uint8_t>((val >> 8) & 0xFF);
    code[offset + 1] = static_cast<uint8_t>(val & 0xFF);
}

uint16_t Chunk::add_constant(Value val) {
    // Reuse identical string/int/float constants to keep chunks compact
    for (size_t i = 0; i < constants.size(); ++i) {
        if (constants[i].kind == val.kind) {
            if (val.kind == ValueKind::String && constants[i].str_val == val.str_val) {
                return static_cast<uint16_t>(i);
            }
            if (val.kind == ValueKind::Int && constants[i].int_val == val.int_val) {
                return static_cast<uint16_t>(i);
            }
        }
    }
    constants.push_back(std::move(val));
    return static_cast<uint16_t>(constants.size() - 1);
}

uint16_t Chunk::read_u16(size_t offset) const {
    return static_cast<uint16_t>((static_cast<uint16_t>(code[offset]) << 8) |
                                 static_cast<uint16_t>(code[offset + 1]));
}

const char* opcode_name(OpCode op) {
    switch (op) {
        case OpCode::OP_CONST: return "OP_CONST";
        case OpCode::OP_NIL: return "OP_NIL";
        case OpCode::OP_TRUE: return "OP_TRUE";
        case OpCode::OP_FALSE: return "OP_FALSE";
        case OpCode::OP_POP: return "OP_POP";
        case OpCode::OP_DUP: return "OP_DUP";
        case OpCode::OP_GET_LOCAL: return "OP_GET_LOCAL";
        case OpCode::OP_SET_LOCAL: return "OP_SET_LOCAL";
        case OpCode::OP_DEF_GLOBAL: return "OP_DEF_GLOBAL";
        case OpCode::OP_GET_GLOBAL: return "OP_GET_GLOBAL";
        case OpCode::OP_SET_GLOBAL: return "OP_SET_GLOBAL";
        case OpCode::OP_ADD: return "OP_ADD";
        case OpCode::OP_SUB: return "OP_SUB";
        case OpCode::OP_MUL: return "OP_MUL";
        case OpCode::OP_DIV: return "OP_DIV";
        case OpCode::OP_MOD: return "OP_MOD";
        case OpCode::OP_NEG: return "OP_NEG";
        case OpCode::OP_BIT_AND: return "OP_BIT_AND";
        case OpCode::OP_BIT_OR: return "OP_BIT_OR";
        case OpCode::OP_BIT_XOR: return "OP_BIT_XOR";
        case OpCode::OP_BIT_NOT: return "OP_BIT_NOT";
        case OpCode::OP_SHL: return "OP_SHL";
        case OpCode::OP_SHR: return "OP_SHR";
        case OpCode::OP_EQ: return "OP_EQ";
        case OpCode::OP_NEQ: return "OP_NEQ";
        case OpCode::OP_LT: return "OP_LT";
        case OpCode::OP_LE: return "OP_LE";
        case OpCode::OP_GT: return "OP_GT";
        case OpCode::OP_GE: return "OP_GE";
        case OpCode::OP_NOT: return "OP_NOT";
        case OpCode::OP_JUMP: return "OP_JUMP";
        case OpCode::OP_JUMP_IF_FALSE: return "OP_JUMP_IF_FALSE";
        case OpCode::OP_JUMP_IF_FALSE_PEEK: return "OP_JUMP_IF_FALSE_PEEK";
        case OpCode::OP_JUMP_IF_TRUE_PEEK: return "OP_JUMP_IF_TRUE_PEEK";
        case OpCode::OP_CALL: return "OP_CALL";
        case OpCode::OP_RETURN: return "OP_RETURN";
        case OpCode::OP_BUILD_LIST: return "OP_BUILD_LIST";
        case OpCode::OP_LEN: return "OP_LEN";
        case OpCode::OP_GET_INDEX: return "OP_GET_INDEX";
        case OpCode::OP_SET_INDEX: return "OP_SET_INDEX";
        case OpCode::OP_NEW_RECORD_NAMED: return "OP_NEW_RECORD_NAMED";
        case OpCode::OP_GET_FIELD: return "OP_GET_FIELD";
        case OpCode::OP_SET_FIELD: return "OP_SET_FIELD";
    }
    return "OP_UNKNOWN";
}

size_t opcode_size(OpCode op) {
    switch (op) {
        case OpCode::OP_CONST:
        case OpCode::OP_GET_LOCAL:
        case OpCode::OP_SET_LOCAL:
        case OpCode::OP_GET_GLOBAL:
        case OpCode::OP_SET_GLOBAL:
        case OpCode::OP_JUMP:
        case OpCode::OP_JUMP_IF_FALSE:
        case OpCode::OP_JUMP_IF_FALSE_PEEK:
        case OpCode::OP_JUMP_IF_TRUE_PEEK:
        case OpCode::OP_BUILD_LIST:
        case OpCode::OP_NEW_RECORD_NAMED:
        case OpCode::OP_GET_FIELD:
        case OpCode::OP_SET_FIELD:
            return 3;
        case OpCode::OP_DEF_GLOBAL:
            return 4;
        case OpCode::OP_CALL:
            return 2;
        default:
            return 1;
    }
}

int opcode_stack_effect(OpCode op, uint16_t operand) {
    switch (op) {
        case OpCode::OP_CONST:
        case OpCode::OP_NIL:
        case OpCode::OP_TRUE:
        case OpCode::OP_FALSE:
        case OpCode::OP_DUP:
        case OpCode::OP_GET_LOCAL:
        case OpCode::OP_GET_GLOBAL:
            return +1;
        case OpCode::OP_POP:
        case OpCode::OP_DEF_GLOBAL:
        case OpCode::OP_JUMP_IF_FALSE:
            return -1;
        case OpCode::OP_SET_LOCAL:
        case OpCode::OP_SET_GLOBAL:
        case OpCode::OP_NEG:
        case OpCode::OP_BIT_NOT:
        case OpCode::OP_NOT:
        case OpCode::OP_LEN:
        case OpCode::OP_GET_FIELD:
        case OpCode::OP_JUMP:
        case OpCode::OP_JUMP_IF_FALSE_PEEK:
        case OpCode::OP_JUMP_IF_TRUE_PEEK:
            return 0;
        case OpCode::OP_ADD:
        case OpCode::OP_SUB:
        case OpCode::OP_MUL:
        case OpCode::OP_DIV:
        case OpCode::OP_MOD:
        case OpCode::OP_BIT_AND:
        case OpCode::OP_BIT_OR:
        case OpCode::OP_BIT_XOR:
        case OpCode::OP_SHL:
        case OpCode::OP_SHR:
        case OpCode::OP_EQ:
        case OpCode::OP_NEQ:
        case OpCode::OP_LT:
        case OpCode::OP_LE:
        case OpCode::OP_GT:
        case OpCode::OP_GE:
        case OpCode::OP_GET_INDEX:
        case OpCode::OP_SET_FIELD:
            return -1;
        case OpCode::OP_SET_INDEX:
            return -2;
        case OpCode::OP_CALL:
            return -static_cast<int>(operand);
        case OpCode::OP_BUILD_LIST:
            return 1 - static_cast<int>(operand);
        case OpCode::OP_NEW_RECORD_NAMED:
            return -2 * static_cast<int>(operand);
        case OpCode::OP_RETURN:
            return -1;
    }
    return 0;
}

std::string disassemble_chunk(const Chunk& chunk, const std::string& name) {
    std::ostringstream oss;
    oss << "== " << name << " ==\n";
    size_t offset = 0;
    int prev_line = -1;
    while (offset < chunk.code.size()) {
        oss << std::right << std::setw(4) << std::setfill('0') << offset << " ";
        int line = chunk.lines[offset];
        if (line == prev_line) {
            oss << "   | ";
        } else {
            oss << std::right << std::setw(4) << std::setfill(' ') << line << " ";
            prev_line = line;
        }

        OpCode op = static_cast<OpCode>(chunk.code[offset]);
        oss << std::left << std::setw(22) << std::setfill(' ') << opcode_name(op);

        switch (op) {
            case OpCode::OP_CONST:
            case OpCode::OP_GET_GLOBAL:
            case OpCode::OP_SET_GLOBAL:
            case OpCode::OP_GET_FIELD:
            case OpCode::OP_SET_FIELD: {
                uint16_t idx = chunk.read_u16(offset + 1);
                oss << std::right << std::setw(4) << idx << " ("
                    << chunk.constants[idx].to_repr() << ")";
                offset += 3;
                break;
            }
            case OpCode::OP_DEF_GLOBAL: {
                uint16_t idx = chunk.read_u16(offset + 1);
                uint8_t is_const = chunk.code[offset + 3];
                oss << std::right << std::setw(4) << idx << " ("
                    << chunk.constants[idx].to_repr()
                    << (is_const ? ", const)" : ", var)");
                offset += 4;
                break;
            }
            case OpCode::OP_GET_LOCAL:
            case OpCode::OP_SET_LOCAL: {
                uint16_t slot = chunk.read_u16(offset + 1);
                oss << "slot=" << slot;
                offset += 3;
                break;
            }
            case OpCode::OP_JUMP:
            case OpCode::OP_JUMP_IF_FALSE:
            case OpCode::OP_JUMP_IF_FALSE_PEEK:
            case OpCode::OP_JUMP_IF_TRUE_PEEK: {
                uint16_t target = chunk.read_u16(offset + 1);
                oss << "-> " << std::right << std::setw(4) << std::setfill('0') << target;
                offset += 3;
                break;
            }
            case OpCode::OP_CALL: {
                uint8_t argc = chunk.code[offset + 1];
                oss << "argc=" << static_cast<unsigned>(argc);
                offset += 2;
                break;
            }
            case OpCode::OP_BUILD_LIST: {
                uint16_t count = chunk.read_u16(offset + 1);
                oss << "count=" << count;
                offset += 3;
                break;
            }
            case OpCode::OP_NEW_RECORD_NAMED: {
                uint16_t count = chunk.read_u16(offset + 1);
                oss << "fields=" << count;
                offset += 3;
                break;
            }
            default:
                offset += 1;
                break;
        }
        oss << "\n";
    }
    return oss.str();
}

std::string disassemble_program(const CompiledProgram& prog) {
    std::ostringstream oss;
    if (prog.main_proc) {
        oss << disassemble_chunk(prog.main_proc->chunk, "<main>");
    }
    for (const auto& p : prog.procs) {
        oss << "\n";
        std::string header = "proc " + p->name + "(";
        for (size_t i = 0; i < p->params.size(); ++i) {
            if (i > 0) header += ", ";
            header += p->params[i];
        }
        header += ")";
        oss << disassemble_chunk(p->chunk, header);
    }
    return oss.str();
}

} // namespace firepot
