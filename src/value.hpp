#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace firepot {

struct Value;
struct ProcObj;
class VM;

using NativeFn = std::function<Value(VM&, const std::vector<Value>&, int)>;

struct ListObj {
    std::vector<Value> items;
};

struct RecordTypeObj {
    std::string name;
    std::vector<std::string> fields;
};

struct RecordObj {
    std::shared_ptr<RecordTypeObj> type;
    std::unordered_map<std::string, Value> fields;
};

struct NativeObj {
    std::string name;
    NativeFn fn;
};

enum class ValueKind {
    Nil,
    Bool,
    Byte,
    Int,
    Float,
    String,
    List,
    Record,
    RecordType,
    Proc,
    Native
};

struct Value {
    ValueKind kind = ValueKind::Nil;
    bool bool_val = false;
    uint8_t byte_val = 0;
    int64_t int_val = 0;
    double float_val = 0.0;
    std::string str_val;
    std::shared_ptr<ListObj> list_val;
    std::shared_ptr<RecordObj> record_val;
    std::shared_ptr<RecordTypeObj> record_type_val;
    std::shared_ptr<ProcObj> proc_val;
    std::shared_ptr<NativeObj> native_val;

    static Value nil();
    static Value make_bool(bool b);
    static Value make_byte(uint8_t b);
    static Value make_int(int64_t v);
    static Value make_float(double v);
    static Value make_string(std::string s);
    static Value make_list(std::vector<Value> items);
    static Value make_record_type(std::shared_ptr<RecordTypeObj> rt);
    static Value make_record(std::shared_ptr<RecordObj> rec);
    static Value make_proc(std::shared_ptr<ProcObj> proc);
    static Value make_native(std::string name, NativeFn fn);

    bool is_truthy() const;
    bool is_integer_like() const { return kind == ValueKind::Int || kind == ValueKind::Byte; }
    bool is_number() const { return is_integer_like() || kind == ValueKind::Float; }
    int64_t as_int64() const;
    double as_double() const;

    std::string type_name() const;
    std::string to_string() const;
    std::string to_repr() const;
    bool equals(const Value& other) const;
};

} // namespace firepot
