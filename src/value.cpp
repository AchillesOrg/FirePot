#include "value.hpp"
#include "bytecode.hpp"

#include <cmath>
#include <iomanip>
#include <sstream>

namespace firepot {

Value Value::nil() {
    return Value{};
}

Value Value::make_bool(bool b) {
    Value v;
    v.kind = ValueKind::Bool;
    v.bool_val = b;
    return v;
}

Value Value::make_byte(uint8_t b) {
    Value v;
    v.kind = ValueKind::Byte;
    v.byte_val = b;
    return v;
}

Value Value::make_int(int64_t n) {
    Value v;
    v.kind = ValueKind::Int;
    v.int_val = n;
    return v;
}

Value Value::make_float(double d) {
    Value v;
    v.kind = ValueKind::Float;
    v.float_val = d;
    return v;
}

Value Value::make_string(std::string s) {
    Value v;
    v.kind = ValueKind::String;
    v.str_val = std::move(s);
    return v;
}

Value Value::make_list(std::vector<Value> items) {
    Value v;
    v.kind = ValueKind::List;
    v.list_val = std::make_shared<ListObj>(ListObj{std::move(items)});
    return v;
}

Value Value::make_record_type(std::shared_ptr<RecordTypeObj> rt) {
    Value v;
    v.kind = ValueKind::RecordType;
    v.record_type_val = std::move(rt);
    return v;
}

Value Value::make_record(std::shared_ptr<RecordObj> rec) {
    Value v;
    v.kind = ValueKind::Record;
    v.record_val = std::move(rec);
    return v;
}

Value Value::make_proc(std::shared_ptr<ProcObj> proc) {
    Value v;
    v.kind = ValueKind::Proc;
    v.proc_val = std::move(proc);
    return v;
}

Value Value::make_native(std::string name, NativeFn fn) {
    Value v;
    v.kind = ValueKind::Native;
    v.native_val = std::make_shared<NativeObj>(NativeObj{std::move(name), std::move(fn)});
    return v;
}

bool Value::is_truthy() const {
    if (kind == ValueKind::Nil) return false;
    if (kind == ValueKind::Bool) return bool_val;
    return true;
}

int64_t Value::as_int64() const {
    if (kind == ValueKind::Byte) return static_cast<int64_t>(byte_val);
    if (kind == ValueKind::Int) return int_val;
    return static_cast<int64_t>(float_val);
}

double Value::as_double() const {
    if (kind == ValueKind::Byte) return static_cast<double>(byte_val);
    if (kind == ValueKind::Int) return static_cast<double>(int_val);
    return float_val;
}

std::string Value::type_name() const {
    switch (kind) {
        case ValueKind::Nil: return "nil";
        case ValueKind::Bool: return "bool";
        case ValueKind::Byte: return "byte";
        case ValueKind::Int: return "int";
        case ValueKind::Float: return "float";
        case ValueKind::String: return "string";
        case ValueKind::List: return "list";
        case ValueKind::Record: return record_val ? record_val->type->name : "record";
        case ValueKind::RecordType: return "record_type";
        case ValueKind::Proc: return "proc";
        case ValueKind::Native: return "native";
    }
    return "unknown";
}

std::string Value::to_string() const {
    switch (kind) {
        case ValueKind::Nil:
            return "nil";
        case ValueKind::Bool:
            return bool_val ? "true" : "false";
        case ValueKind::Byte: {
            std::ostringstream oss;
            oss << "0x" << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
                << static_cast<unsigned>(byte_val);
            return oss.str();
        }
        case ValueKind::Int:
            return std::to_string(int_val);
        case ValueKind::Float: {
            std::ostringstream oss;
            oss << std::setprecision(15) << float_val;
            return oss.str();
        }
        case ValueKind::String:
            return str_val;
        case ValueKind::List: {
            std::string out = "[";
            if (list_val) {
                for (size_t i = 0; i < list_val->items.size(); ++i) {
                    if (i > 0) out += ", ";
                    out += list_val->items[i].to_repr();
                }
            }
            out += "]";
            return out;
        }
        case ValueKind::Record: {
            if (!record_val || !record_val->type) return "<record>";
            std::string out = record_val->type->name + " { ";
            for (size_t i = 0; i < record_val->type->fields.size(); ++i) {
                if (i > 0) out += ", ";
                const auto& fname = record_val->type->fields[i];
                out += fname + ": ";
                auto it = record_val->fields.find(fname);
                if (it != record_val->fields.end()) {
                    out += it->second.to_repr();
                } else {
                    out += "nil";
                }
            }
            out += " }";
            return out;
        }
        case ValueKind::RecordType:
            return "<record " + (record_type_val ? record_type_val->name : "?") + ">";
        case ValueKind::Proc:
            return "<proc " + (proc_val ? proc_val->name : "?") + ">";
        case ValueKind::Native:
            return "<native " + (native_val ? native_val->name : "?") + ">";
    }
    return "nil";
}

std::string Value::to_repr() const {
    if (kind == ValueKind::String) {
        std::string out = "\"";
        for (char c : str_val) {
            switch (c) {
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                case '\\': out += "\\\\"; break;
                case '"': out += "\\\""; break;
                default: out.push_back(c); break;
            }
        }
        out.push_back('"');
        return out;
    }
    return to_string();
}

bool Value::equals(const Value& other) const {
    if (is_number() && other.is_number()) {
        if (kind == ValueKind::Float || other.kind == ValueKind::Float) {
            return as_double() == other.as_double();
        }
        return as_int64() == other.as_int64();
    }
    if (kind != other.kind) return false;
    switch (kind) {
        case ValueKind::Nil: return true;
        case ValueKind::Bool: return bool_val == other.bool_val;
        case ValueKind::String: return str_val == other.str_val;
        case ValueKind::List: {
            if (list_val == other.list_val) return true;
            if (!list_val || !other.list_val) return false;
            if (list_val->items.size() != other.list_val->items.size()) return false;
            for (size_t i = 0; i < list_val->items.size(); ++i) {
                if (!list_val->items[i].equals(other.list_val->items[i])) return false;
            }
            return true;
        }
        case ValueKind::Record:
            return record_val == other.record_val;
        case ValueKind::RecordType:
            return record_type_val == other.record_type_val;
        case ValueKind::Proc:
            return proc_val == other.proc_val;
        case ValueKind::Native:
            return native_val == other.native_val;
        default:
            return false;
    }
}

} // namespace firepot
