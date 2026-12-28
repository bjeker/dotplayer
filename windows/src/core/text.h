// Small text helpers. All text in the app is UTF-8.
#pragma once
#include <cctype>
#include <filesystem>
#include <string>

inline std::string lowerAscii(std::string text) {
    for (char& c : text) c = char(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

inline std::string toUtf8String(const std::filesystem::path& path) {
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}
