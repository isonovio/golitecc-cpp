#pragma once
#include <cstddef>
#include <format>
#include <string>
#include <utility>

namespace golite::arm {

struct StaticStr {
    std::string id;      // with leading "."
    std::string content; // the .asciz string (escapes preserved)
    int size;            // byte count, including null

    auto fmt_decl() const -> std::string {
        auto s = std::format("{}:\n", id);
        s += std::format("\t\t.asciz \"{}\"\n", content);
        s += std::format("\t\t.size \"{}\", {}\n", id, size);
        return s;
    }
};

// golite str -> .asciz
//  replate \\n -> \n, %d -> %ld, re-escape \n
inline auto to_arm_string(std::string s) -> std::pair<std::string, int> {
    // unescape \n for counting
    for (std::size_t i = 0; i + 1 < s.size(); ++i)
        if (s[i] == '\\' && s[i + 1] == 'n') {
            s.replace(i, 2, "\n");
        }
    // %d → %ld
    for (std::size_t i = 0; i + 1 < s.size(); ++i)
        if (s[i] == '%' && s[i + 1] == 'd') {
            s.replace(i, 2, "%ld");
            i += 2;
        }
    int len = static_cast<int>(s.size()) + 1; // +1 for null
    // re-escape newlines for .asciz
    for (std::size_t i = 0; i < s.size(); ++i)
        if (s[i] == '\n') {
            s.replace(i, 1, "\\n");
            ++i; // skip the inserted 'n'
        }
    return {std::move(s), len};
}
} // namespace golite::arm
