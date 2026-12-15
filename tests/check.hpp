#pragma once
#include <stdexcept>
#include <string>

// Always run checks, including in Release builds with NDEBUG.
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error( \
    std::string(__FILE__) + ":" + std::to_string(__LINE__) + " failed: " #condition); } while (false)

template<class E, class F>
void throws(F call) {
    try { call(); } catch (const E&) { return; }
    throw std::runtime_error("Expected an exception");
}
