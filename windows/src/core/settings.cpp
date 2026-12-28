#include "settings.h"
#include <fstream>

Settings::Settings(std::filesystem::path file) : file_(std::move(file)) {
    std::ifstream in(file_, std::ios::binary);
    std::string line;
    for (int count = 0; count < 32 && std::getline(in, line); count++) {
        const size_t equals = line.find('=');
        if (equals != std::string::npos && line.size() < 4096) values_[line.substr(0, equals)] = line.substr(equals + 1);
    }
}

std::string Settings::get(const std::string& key) const {
    const auto found = values_.find(key);
    return found == values_.end() ? "" : found->second;
}

void Settings::set(const std::string& key, const std::string& value) {
    values_[key] = value;
    std::error_code error;
    std::filesystem::create_directories(file_.parent_path(), error);
    std::ofstream out(file_, std::ios::binary | std::ios::trunc);
    for (const auto& [name, text] : values_) out << name << '=' << text << '\n';
}

void Settings::forget() {
    values_.clear();
    std::error_code error;
    std::filesystem::remove(file_, error);
}
