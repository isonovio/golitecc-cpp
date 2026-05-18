#pragma once
#include "compiler_phase.hpp"
#include "lexeme_stream.hpp"

namespace golite {

template <Phase P> struct Compiler;

template <> struct Compiler<Phase::Lexing> {
    LexemeStream lexemes;
};

} // namespace golite
