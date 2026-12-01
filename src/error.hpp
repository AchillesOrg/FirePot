#pragma once

#include <stdexcept>
#include <string>

namespace firepot {

struct FirePotError : public std::runtime_error {
    int line;
    int column;
    std::string stage;

    FirePotError(std::string stage_name, int ln, int col, const std::string& msg)
        : std::runtime_error(format_message(stage_name, ln, col, msg)),
          line(ln),
          column(col),
          stage(std::move(stage_name)) {}

    static std::string format_message(const std::string& stage_name, int ln, int col, const std::string& msg) {
        std::string out = "[" + stage_name + " error";
        if (ln > 0) {
            out += " at line " + std::to_string(ln);
            if (col > 0) {
                out += ":" + std::to_string(col);
            }
        }
        out += "] " + msg;
        return out;
    }
};

} // namespace firepot
