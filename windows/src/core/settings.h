// A few saved preferences, kept as "key=value" lines in one small file.
#pragma once
#include <filesystem>
#include <map>
#include <string>

class Settings {
public:
    explicit Settings(std::filesystem::path file);
    std::string get(const std::string& key) const;
    void set(const std::string& key, const std::string& value);
    void forget();  // deletes the file and everything in memory

private:
    std::filesystem::path file_;
    std::map<std::string, std::string> values_;
};
