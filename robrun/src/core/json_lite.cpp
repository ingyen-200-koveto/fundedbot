#include "core/json_lite.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace rr::json {
namespace {

void SkipWs(std::string_view t, std::size_t& i) {
    while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r')) {
        ++i;
    }
}

bool IsDigit(char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }

bool ParseStringToken(std::string_view t, std::size_t& i, std::string& out) {
    if (i >= t.size() || t[i] != '"') {
        return false;
    }
    ++i;
    out.clear();
    while (i < t.size()) {
        const char c = t[i++];
        if (c == '"') {
            return true;
        }
        if (c != '\\') {
            out.push_back(c);
            continue;
        }
        if (i >= t.size()) {
            return false;
        }
        const char e = t[i++];
        switch (e) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u':
                if (i + 4 > t.size()) {
                    return false;
                }
                i += 4;
                out.push_back('?');
                break;
            default:
                return false;
        }
    }
    return false;
}

bool ParseNumberToken(std::string_view t, std::size_t& i, double& out) {
    const std::size_t start = i;
    if (i < t.size() && (t[i] == '-' || t[i] == '+')) {
        ++i;
    }
    bool digits = false;
    while (i < t.size() && IsDigit(t[i])) {
        ++i;
        digits = true;
    }
    if (i < t.size() && t[i] == '.') {
        ++i;
        while (i < t.size() && IsDigit(t[i])) {
            ++i;
            digits = true;
        }
    }
    if (digits && i < t.size() && (t[i] == 'e' || t[i] == 'E')) {
        ++i;
        if (i < t.size() && (t[i] == '-' || t[i] == '+')) {
            ++i;
        }
        while (i < t.size() && IsDigit(t[i])) {
            ++i;
        }
    }
    if (!digits) {
        return false;
    }
    const std::string text(t.substr(start, i - start));
    out = std::strtod(text.c_str(), nullptr);
    return true;
}

const Value* Find(const Object& o, std::string_view key) {
    const auto it = o.find(std::string(key));
    return it == o.end() ? nullptr : &it->second;
}

}  // namespace

std::optional<Object> Parse(std::string_view t) {
    Object obj;
    std::size_t i = 0;
    SkipWs(t, i);
    if (i >= t.size() || t[i] != '{') {
        return std::nullopt;
    }
    ++i;
    SkipWs(t, i);
    if (i < t.size() && t[i] == '}') {
        return obj;
    }
    while (i < t.size()) {
        SkipWs(t, i);
        std::string key;
        if (!ParseStringToken(t, i, key)) {
            return std::nullopt;
        }
        SkipWs(t, i);
        if (i >= t.size() || t[i] != ':') {
            return std::nullopt;
        }
        ++i;
        SkipWs(t, i);
        if (i >= t.size()) {
            return std::nullopt;
        }
        Value v;
        if (t[i] == '"') {
            if (!ParseStringToken(t, i, v.string)) {
                return std::nullopt;
            }
            v.type = Type::String;
        } else if (t.compare(i, 4, "true") == 0) {
            i += 4;
            v.type = Type::Bool;
            v.boolean = true;
        } else if (t.compare(i, 5, "false") == 0) {
            i += 5;
            v.type = Type::Bool;
            v.boolean = false;
        } else if (t.compare(i, 4, "null") == 0) {
            i += 4;
            v.type = Type::Null;
        } else {
            if (!ParseNumberToken(t, i, v.number)) {
                return std::nullopt;
            }
            v.type = Type::Number;
        }
        obj[key] = std::move(v);
        SkipWs(t, i);
        if (i < t.size() && t[i] == ',') {
            ++i;
            continue;
        }
        if (i < t.size() && t[i] == '}') {
            ++i;
            return obj;
        }
        return std::nullopt;
    }
    return std::nullopt;
}

std::string Escape(std::string_view in) {
    std::string out;
    out.reserve(in.size() + 8);
    for (const char c : in) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04X", static_cast<unsigned>(c) & 0xFFu);
                    out += buf;
                } else {
                    out.push_back(c);
                }
                break;
        }
    }
    return out;
}

void Writer::Num(std::string_view key, double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.6g", v);
    entries_.emplace_back("  \"" + Escape(key) + "\": " + buf);
}

void Writer::Int(std::string_view key, long long v) {
    entries_.emplace_back("  \"" + Escape(key) + "\": " + std::to_string(v));
}

void Writer::Hex(std::string_view key, std::uint64_t v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%llX", static_cast<unsigned long long>(v));
    entries_.emplace_back("  \"" + Escape(key) + "\": \"" + buf + "\"");
}

void Writer::Bool(std::string_view key, bool v) {
    entries_.emplace_back("  \"" + Escape(key) + "\": " + (v ? "true" : "false"));
}

void Writer::Str(std::string_view key, std::string_view v) {
    entries_.emplace_back("  \"" + Escape(key) + "\": \"" + Escape(v) + "\"");
}

std::string Writer::Finish() const {
    std::string out = "{\n";
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        out += entries_[i];
        if (i + 1 < entries_.size()) {
            out += ',';
        }
        out += '\n';
    }
    out += "}\n";
    return out;
}

bool Has(const Object& o, std::string_view key) { return Find(o, key) != nullptr; }

double GetNum(const Object& o, std::string_view key, double fallback) {
    const Value* v = Find(o, key);
    if (v == nullptr) {
        return fallback;
    }
    if (v->type == Type::Number) {
        return v->number;
    }
    if (v->type == Type::String) {
        return std::strtod(v->string.c_str(), nullptr);
    }
    if (v->type == Type::Bool) {
        return v->boolean ? 1.0 : 0.0;
    }
    return fallback;
}

long long GetInt(const Object& o, std::string_view key, long long fallback) {
    const Value* v = Find(o, key);
    if (v == nullptr) {
        return fallback;
    }
    if (v->type == Type::Number) {
        return static_cast<long long>(v->number);
    }
    if (v->type == Type::String) {
        return std::strtoll(v->string.c_str(), nullptr, 0);
    }
    if (v->type == Type::Bool) {
        return v->boolean ? 1 : 0;
    }
    return fallback;
}

bool GetBool(const Object& o, std::string_view key, bool fallback) {
    const Value* v = Find(o, key);
    if (v == nullptr) {
        return fallback;
    }
    if (v->type == Type::Bool) {
        return v->boolean;
    }
    if (v->type == Type::Number) {
        return v->number != 0.0;
    }
    if (v->type == Type::String) {
        return v->string == "true" || v->string == "1";
    }
    return fallback;
}

std::string GetStr(const Object& o, std::string_view key, std::string_view fallback) {
    const Value* v = Find(o, key);
    if (v == nullptr || v->type != Type::String) {
        return std::string(fallback);
    }
    return v->string;
}

std::uint64_t GetU64(const Object& o, std::string_view key, std::uint64_t fallback) {
    const Value* v = Find(o, key);
    if (v == nullptr) {
        return fallback;
    }
    if (v->type == Type::String) {
        return std::strtoull(v->string.c_str(), nullptr, 0);
    }
    if (v->type == Type::Number) {
        if (v->number < 0.0) {
            return fallback;
        }
        return static_cast<std::uint64_t>(v->number);
    }
    return fallback;
}

bool ReadFile(const std::string& path, std::string& out, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot open " + path;
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

bool WriteFile(const std::string& path, std::string_view data, std::string& error) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "cannot write " + path;
        return false;
    }
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!out) {
        error = "write failed on " + path;
        return false;
    }
    return true;
}

}  // namespace rr::json
