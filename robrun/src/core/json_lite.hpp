#pragma once

// Flat JSON object reader/writer. Values may be number, bool, string or null.
// Nested objects and arrays are rejected on parse; nesting is expressed with
// dotted keys ("esp.enemy.r") so every config file stays one level deep.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace rr::json {

enum class Type : std::uint8_t { Null, Number, Bool, String };

struct Value {
    Type type = Type::Null;
    double number = 0.0;
    bool boolean = false;
    std::string string;
};

using Object = std::unordered_map<std::string, Value>;

std::optional<Object> Parse(std::string_view text);
std::string Escape(std::string_view in);

class Writer {
public:
    void Num(std::string_view key, double v);
    void Int(std::string_view key, long long v);
    void Hex(std::string_view key, std::uint64_t v);
    void Bool(std::string_view key, bool v);
    void Str(std::string_view key, std::string_view v);
    std::string Finish() const;

private:
    std::vector<std::string> entries_;
};

bool Has(const Object& o, std::string_view key);
double GetNum(const Object& o, std::string_view key, double fallback);
long long GetInt(const Object& o, std::string_view key, long long fallback);
bool GetBool(const Object& o, std::string_view key, bool fallback);
std::string GetStr(const Object& o, std::string_view key, std::string_view fallback);
std::uint64_t GetU64(const Object& o, std::string_view key, std::uint64_t fallback);

bool ReadFile(const std::string& path, std::string& out, std::string& error);
bool WriteFile(const std::string& path, std::string_view data, std::string& error);

}  // namespace rr::json
