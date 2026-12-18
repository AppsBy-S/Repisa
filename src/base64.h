#pragma once
#include <optional>
#include <string>
#include <string_view>

inline std::string aBase64(std::string_view s) {
    constexpr char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; std::string r;
    for (size_t i = 0; i < s.size(); i += 3) {
        unsigned v = 0; const size_t n = s.size() - i < 3 ? s.size() - i : 3;
        for (size_t k = 0; k < 3; ++k) v = v << 8 | (k < n ? static_cast<unsigned char>(s[i + k]) : 0);
        for (size_t k = 0; k < 4; ++k) r += k <= n ? t[v >> (18 - 6 * k) & 63] : '=';
    }
    return r;
}

inline std::optional<std::string> deBase64(std::string_view s) {
    if (s.size() % 4) return std::nullopt;
    std::string r;
    for (size_t i = 0; i < s.size(); i += 4) {
        unsigned v = 0; int relleno = 0;
        for (size_t k = 0; k < 4; ++k) {
            const char c = s[i + k]; int x = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
            if (c == '=' && k >= 2 && i + 4 == s.size()) { x = 0; ++relleno; } else if (x < 0 || relleno) return std::nullopt;
            v = v << 6 | unsigned(x);
        }
        for (int k = 0; k < 3 - relleno; ++k) r += char(v >> (16 - 8 * k) & 255);
    }
    return r;
}
