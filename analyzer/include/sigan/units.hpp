#pragma once
// Parses numbers with SI suffixes: 200u, 10M, 1.5k, 2e-6, 100us, 10MHz.
#include <cstdlib>
#include <string>

namespace sigan {

inline bool parse_value(std::string s, double& out) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(s.begin());
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    for (std::size_t i = 0; i < s.size();) { if (s[i] == ' ') s.erase(i, 1); else ++i; }
    if (s.empty()) return false;
    char* end = nullptr;
    double v = std::strtod(s.c_str(), &end);
    if (end == s.c_str()) return false;
    std::string rest(end);
    if (rest.size() >= 2 && (rest.substr(rest.size() - 2) == "Hz" || rest.substr(rest.size() - 2) == "hz")) rest.resize(rest.size() - 2);
    else if (!rest.empty() && rest.back() == 's') rest.pop_back();
    if (rest.size() == 1) {
        switch (rest[0]) {
            case 'G': v *= 1e9; break; case 'M': v *= 1e6; break; case 'k': case 'K': v *= 1e3; break;
            case 'm': v *= 1e-3; break; case 'u': v *= 1e-6; break; case 'n': v *= 1e-9; break; default: return false;
        }
    } else if (!rest.empty()) {
        return false;
    }
    out = v;
    return true;
}

}  // namespace sigan
