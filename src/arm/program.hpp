#pragma once
#include "func.hpp"
#include "str.hpp"
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace golite::arm {

struct Program {
    std::string arch = "armv8-a";
    std::string filename; // with .s suffix

    std::vector<std::pair<std::string, bool>> global_vars; // (name, _)
    std::vector<StaticStr> static_strs;
    std::vector<Function> functions;

    explicit Program(std::string_view src)
        : filename{std::string{src} + ".s"} {}

    auto add_global_var(std::string_view name) -> void {
        global_vars.emplace_back(std::string{name}, true);
    }
    auto add_static_str(std::string_view id, std::string orig) -> void {
        auto [content, size] = to_arm_string(std::move(orig));
        static_strs.push_back(StaticStr{"." + std::string{id}, content, size});
    }
    auto get_global_label(std::string_view id) const -> std::string {
        for (const auto &[name, _] : global_vars)
            if (name == id)
                return name;
        return "." + std::string{id};
    }
    auto add_func(std::string_view fn_id) -> Function & {
        functions.emplace_back(fn_id);
        return functions.back();
    }

    auto fmt() const -> std::string {
        auto s = std::format("\t\t.arch {}\n\n", arch);

        s += "// Global Variables:\n";
        for (const auto &[name, _] : global_vars)
            s += std::format(".comm {}, 8, 8\n", name);
        s += "\n";

        s += "// Static Strings:\n";
        for (const auto &ss : static_strs)
            s += ss.fmt_decl() + "\n";
        s += "\n";

        s += "// Functions:\n\t\t.text\n\n";
        for (const auto &fn : functions)
            s += fn.fmt() + "\n\n";

        return s;
    }
};

} // namespace golite::arm
