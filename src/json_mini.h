#pragma once

#include <cctype>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace edudll::json {

enum class Type {
    Null,
    Bool,
    Number,
    String,
    Array,
    Object,
};

struct Value {
    Type type = Type::Null;
    bool boolVal = false;
    double numVal = 0.0;
    std::string strVal;
    std::vector<Value> arrVal;
    std::map<std::string, Value> objVal;

    bool IsNull() const { return type == Type::Null; }
    bool IsBool() const { return type == Type::Bool; }
    bool IsNumber() const { return type == Type::Number; }
    bool IsString() const { return type == Type::String; }
    bool IsArray() const { return type == Type::Array; }
    bool IsObject() const { return type == Type::Object; }

    const Value* Get(const std::string& key) const {
        if (type != Type::Object) return nullptr;
        auto it = objVal.find(key);
        return (it != objVal.end()) ? &it->second : nullptr;
    }

    std::string GetString(const std::string& key, const std::string& def = "") const {
        const Value* v = Get(key);
        return (v && v->IsString()) ? v->strVal : def;
    }

    double GetNumber(const std::string& key, double def = 0.0) const {
        const Value* v = Get(key);
        return (v && v->IsNumber()) ? v->numVal : def;
    }

    int64_t GetInt(const std::string& key, int64_t def = 0) const {
        const Value* v = Get(key);
        return (v && v->IsNumber()) ? static_cast<int64_t>(v->numVal) : def;
    }

    bool GetBool(const std::string& key, bool def = false) const {
        const Value* v = Get(key);
        return (v && v->IsBool()) ? v->boolVal : def;
    }
};

namespace detail {

inline void AppendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

class Parser {
public:
    explicit Parser(const std::string& input) : s_(input) {
        // Strip UTF-8 BOM if present
        if (s_.size() >= 3 &&
            static_cast<unsigned char>(s_[0]) == 0xEF &&
            static_cast<unsigned char>(s_[1]) == 0xBB &&
            static_cast<unsigned char>(s_[2]) == 0xBF) {
            pos_ = 3;
        }
    }

    bool Parse(Value& out, std::string& err) {
        SkipWs();
        if (!ParseValue(out, err, 0)) return false;
        SkipWs();
        if (pos_ != s_.size()) {
            err = "Unexpected trailing characters at position " + std::to_string(pos_);
            return false;
        }
        return true;
    }

private:
    const std::string& s_;
    size_t pos_ = 0;

    void SkipWs() {
        while (pos_ < s_.size()) {
            char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool Match(const char* lit) {
        size_t len = 0;
        while (lit[len]) ++len;
        if (pos_ + len <= s_.size() && s_.compare(pos_, len, lit) == 0) {
            pos_ += len;
            return true;
        }
        return false;
    }

    bool ParseHex4(uint32_t& out) {
        if (pos_ + 4 > s_.size()) return false;
        uint32_t val = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s_[pos_++];
            val <<= 4;
            if (c >= '0' && c <= '9') val |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') val |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') val |= static_cast<uint32_t>(c - 'A' + 10);
            else return false;
        }
        out = val;
        return true;
    }

    bool ParseString(std::string& out, std::string& err) {
        if (pos_ >= s_.size() || s_[pos_] != '"') {
            err = "Expected '\"' at position " + std::to_string(pos_);
            return false;
        }
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) {
                    err = "Unterminated escape sequence";
                    return false;
                }
                char esc = s_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!ParseHex4(cp)) {
                            err = "Invalid unicode escape";
                            return false;
                        }
                        if (cp >= 0xD800u && cp <= 0xDBFFu && pos_ + 2 <= s_.size() &&
                            s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            uint32_t low = 0;
                            if (!ParseHex4(low) || low < 0xDC00u || low > 0xDFFFu) {
                                err = "Invalid unicode surrogate pair";
                                return false;
                            }
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                        }
                        AppendUtf8(out, cp);
                        break;
                    }
                    default:
                        err = "Invalid escape character";
                        return false;
                }
            } else {
                out.push_back(c);
            }
        }
        err = "Unterminated string";
        return false;
    }

    bool ParseNumber(double& out, std::string& err) {
        size_t start = pos_;
        if (pos_ < s_.size() && s_[pos_] == '-') ++pos_;
        if (pos_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[pos_]))) {
            err = "Invalid number at position " + std::to_string(start);
            return false;
        }
        while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        if (pos_ < s_.size() && s_[pos_] == '.') {
            ++pos_;
            if (pos_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[pos_]))) {
                err = "Invalid fractional number at position " + std::to_string(start);
                return false;
            }
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            if (pos_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[pos_]))) {
                err = "Invalid exponent at position " + std::to_string(start);
                return false;
            }
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        std::string numStr = s_.substr(start, pos_ - start);
        char* endPtr = nullptr;
        out = std::strtod(numStr.c_str(), &endPtr);
        if (!endPtr || endPtr != numStr.c_str() + numStr.size()) {
            err = "Failed to parse number";
            return false;
        }
        return true;
    }

    bool ParseArray(Value& out, std::string& err, int depth) {
        out.type = Type::Array;
        ++pos_; // skip '['
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == ']') {
            ++pos_;
            return true;
        }
        while (pos_ < s_.size()) {
            Value elem;
            if (!ParseValue(elem, err, depth + 1)) return false;
            out.arrVal.push_back(std::move(elem));
            SkipWs();
            if (pos_ >= s_.size()) break;
            if (s_[pos_] == ',') {
                ++pos_;
                SkipWs();
            } else if (s_[pos_] == ']') {
                ++pos_;
                return true;
            } else {
                err = "Expected ',' or ']' at position " + std::to_string(pos_);
                return false;
            }
        }
        err = "Unterminated array";
        return false;
    }

    bool ParseObject(Value& out, std::string& err, int depth) {
        out.type = Type::Object;
        ++pos_; // skip '{'
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == '}') {
            ++pos_;
            return true;
        }
        while (pos_ < s_.size()) {
            SkipWs();
            std::string key;
            if (!ParseString(key, err)) return false;
            SkipWs();
            if (pos_ >= s_.size() || s_[pos_] != ':') {
                err = "Expected ':' at position " + std::to_string(pos_);
                return false;
            }
            ++pos_;
            SkipWs();
            Value val;
            if (!ParseValue(val, err, depth + 1)) return false;
            out.objVal[std::move(key)] = std::move(val);
            SkipWs();
            if (pos_ >= s_.size()) break;
            if (s_[pos_] == ',') {
                ++pos_;
                SkipWs();
            } else if (s_[pos_] == '}') {
                ++pos_;
                return true;
            } else {
                err = "Expected ',' or '}' at position " + std::to_string(pos_);
                return false;
            }
        }
        err = "Unterminated object";
        return false;
    }

    bool ParseValue(Value& out, std::string& err, int depth) {
        if (depth > 64) {
            err = "JSON nesting too deep";
            return false;
        }
        SkipWs();
        if (pos_ >= s_.size()) {
            err = "Unexpected end of input";
            return false;
        }
        char c = s_[pos_];
        if (c == '{') return ParseObject(out, err, depth);
        if (c == '[') return ParseArray(out, err, depth);
        if (c == '"') {
            out.type = Type::String;
            return ParseString(out.strVal, err);
        }
        if (c == 't' && Match("true")) {
            out.type = Type::Bool;
            out.boolVal = true;
            return true;
        }
        if (c == 'f' && Match("false")) {
            out.type = Type::Bool;
            out.boolVal = false;
            return true;
        }
        if (c == 'n' && Match("null")) {
            out.type = Type::Null;
            return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            out.type = Type::Number;
            return ParseNumber(out.numVal, err);
        }
        err = "Unexpected character at position " + std::to_string(pos_);
        return false;
    }
};

} // namespace detail

inline bool Parse(const std::string& input, Value& out, std::string& err) {
    detail::Parser p(input);
    return p.Parse(out, err);
}

} // namespace edudll::json
