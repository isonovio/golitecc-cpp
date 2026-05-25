#pragma once

namespace golite {

template <class... Ts> struct overloaded : Ts... {
    using Ts::operator()...;
};

} // namespace golite
