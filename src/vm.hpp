#pragma once

#include "bytecode.hpp"
#include "value.hpp"

#include <iostream>
#include <ostream>
#include <string>
#include <unordered_map>
#include <vector>

namespace firepot {

class VM {
public:
    explicit VM(std::ostream& out = std::cout);

    Value run(const CompiledProgram& program);
    Value eval_source(const std::string& source, bool repl_mode = false);

    std::ostream& output() { return out_; }

private:
    struct GlobalEntry {
        Value value;
        bool is_const = false;
    };

    struct CallFrame {
        std::shared_ptr<ProcObj> proc;
        size_t ip = 0;
        size_t base_slot = 0;
    };

    void register_builtins();
    Value pop(int line);
    const Value& peek(size_t distance, int line) const;
    void call_value(const Value& callee, uint8_t argc, int line);

    std::ostream& out_;
    std::vector<Value> stack_;
    std::vector<CallFrame> frames_;
    std::unordered_map<std::string, GlobalEntry> globals_;
};

} // namespace firepot
