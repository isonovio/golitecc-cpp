#pragma once
#include <array>
#include <string_view>
#include <utility>

namespace golite::arm {

// general-purpose registers.
enum class Reg {
    X0,
    X1,
    X2,
    X3,
    X4,
    X5,
    X6,
    X7,
    X8,
    X9,
    X10,
    X11,
    X12,
    X13,
    X14,
    X15,
    X16, // scratch — reserved
    X17, // scratch — reserved
    X18,
    X19,
    X20,
    X21,
    X22,
    X23,
    X24,
    X25,
    X26,
    X27,
    X28,
    X29, // frame pointer — reserved
    X30, // link register — reserved
    SP,
    PC,
};

constexpr auto fmt_reg(Reg r) -> std::string_view {
    switch (r) {
    case Reg::X0:
        return "x0";
    case Reg::X1:
        return "x1";
    case Reg::X2:
        return "x2";
    case Reg::X3:
        return "x3";
    case Reg::X4:
        return "x4";
    case Reg::X5:
        return "x5";
    case Reg::X6:
        return "x6";
    case Reg::X7:
        return "x7";
    case Reg::X8:
        return "x8";
    case Reg::X9:
        return "x9";
    case Reg::X10:
        return "x10";
    case Reg::X11:
        return "x11";
    case Reg::X12:
        return "x12";
    case Reg::X13:
        return "x13";
    case Reg::X14:
        return "x14";
    case Reg::X15:
        return "x15";
    case Reg::X16:
        return "x16";
    case Reg::X17:
        return "x17";
    case Reg::X18:
        return "x18";
    case Reg::X19:
        return "x19";
    case Reg::X20:
        return "x20";
    case Reg::X21:
        return "x21";
    case Reg::X22:
        return "x22";
    case Reg::X23:
        return "x23";
    case Reg::X24:
        return "x24";
    case Reg::X25:
        return "x25";
    case Reg::X26:
        return "x26";
    case Reg::X27:
        return "x27";
    case Reg::X28:
        return "x28";
    case Reg::X29:
        return "x29";
    case Reg::X30:
        return "x30";
    case Reg::SP:
        return "sp";
    case Reg::PC:
        return "pc";
    }
    std::unreachable();
}

// -- register lists ---------------------------------------------------------

inline constexpr std::array arg_regs = {
    Reg::X0, Reg::X1, Reg::X2, Reg::X3, Reg::X4, Reg::X5, Reg::X6, Reg::X7,
};

inline constexpr std::array caller_saved = {
    Reg::X0,  Reg::X1,  Reg::X2,  Reg::X3,  Reg::X4,
    Reg::X5,  Reg::X6,  Reg::X7,  Reg::X9,  Reg::X10,
    Reg::X11, Reg::X12, Reg::X13, Reg::X14, Reg::X15,
};

inline constexpr std::array callee_saved = {
    Reg::X19, Reg::X20, Reg::X21, Reg::X22, Reg::X23,
    Reg::X24, Reg::X25, Reg::X26, Reg::X27, Reg::X28,
};

inline constexpr std::array scratch_regs = {Reg::X16, Reg::X17};

} // namespace golite::arm
