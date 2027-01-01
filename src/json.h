#pragma once

#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace zw {

struct Json {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool boolean = false;
    double number = 0.0;
    std::string str;
    std::vector<Json> arr;
    std::map<std::string, Json> obj;

    const Json* get(const std::string& key) const {
        if (type != Object) return nullptr;
        auto it = obj.find(key);
        return it == obj.end() ? nullptr : &it->second;
    }
    std::string getString(const std::string& key, const std::string& def = "") const {
        const Json* v = get(key);
        return (v && v->type == String) ? v->str : def;
    }
    bool getBool(const std::string& key, bool def = false) const {
        const Json* v = get(key);
        return (v && v->type == Bool) ? v->boolean : def;
    }
    double getNumber(const std::string& key, double def = 0.0) const {
        const Json* v = get(key);
        return (v && v->type == Number) ? v->number : def;
    }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& text) : p_(text.data()), end_(text.data() + text.size()) {}

    bool parse(Json& out) {
        skipWs();
        if (!parseValue(out, 0)) return false;
        skipWs();
        if (p_ != end_) return fail("trailing characters");
        return true;
    }

    const std::string& error() const { return errorMsg_; }

private:
    const char* p_;
    const char* end_;
    std::string errorMsg_;

    static void appendUtf8(std::string& out, uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    void skipWs() {
        while (p_ < end_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\r' || *p_ == '\n')) ++p_;
    }

    bool fail(const std::string& msg) {
        if (errorMsg_.empty()) errorMsg_ = msg;
        return false;
    }

    bool parseHex4(uint32_t& value) {
        if (end_ - p_ < 4) return fail("bad unicode escape");
        value = 0;
        for (int i = 0; i < 4; ++i) {
            char c = *p_++;
            value <<= 4;
            if (c >= '0' && c <= '9') value |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') value |= static_cast<uint32_t>(10 + c - 'a');
            else if (c >= 'A' && c <= 'F') value |= static_cast<uint32_t>(10 + c - 'A');
            else return fail("bad unicode escape");
        }
        return true;
    }

    bool parseString(std::string& out) {
        if (p_ >= end_ || *p_ != '"') return fail("expected string");
        ++p_;
        out.clear();
        while (p_ < end_) {
            unsigned char c = static_cast<unsigned char>(*p_++);
            if (c == '"') return true;
            if (c == '\\') {
                if (p_ >= end_) return fail("bad escape");
                char e = *p_++;
                switch (e) {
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
                        if (!parseHex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF) {
                            if (end_ - p_ >= 2 && p_[0] == '\\' && p_[1] == 'u') {
                                p_ += 2;
                                uint32_t low = 0;
                                if (!parseHex4(low)) return false;
                                if (low >= 0xDC00 && low <= 0xDFFF) {
                                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                                }
                            }
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default: return fail("bad escape");
                }
            } else if (c < 0x20) {
                return fail("control char in string");
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
        return fail("unterminated string");
    }

    bool parseValue(Json& out, int depth) {
        if (depth > 80) return fail("json too deep");
        skipWs();
        if (p_ >= end_) return fail("unexpected end");
        char c = *p_;
        if (c == '{') {
            ++p_;
            out.type = Json::Object;
            out.obj.clear();
            skipWs();
            if (p_ < end_ && *p_ == '}') { ++p_; return true; }
            while (true) {
                skipWs();
                std::string key;
                if (!parseString(key)) return false;
                skipWs();
                if (p_ >= end_ || *p_ != ':') return fail("expected ':'");
                ++p_;
                Json val;
                if (!parseValue(val, depth + 1)) return false;
                out.obj[key] = std::move(val);
                skipWs();
                if (p_ >= end_) return fail("unterminated object");
                if (*p_ == ',') { ++p_; continue; }
                if (*p_ == '}') { ++p_; return true; }
                return fail("expected ',' or '}'");
            }
        }
        if (c == '[') {
            ++p_;
            out.type = Json::Array;
            out.arr.clear();
            skipWs();
            if (p_ < end_ && *p_ == ']') { ++p_; return true; }
            while (true) {
                Json val;
                if (!parseValue(val, depth + 1)) return false;
                out.arr.push_back(std::move(val));
                skipWs();
                if (p_ >= end_) return fail("unterminated array");
                if (*p_ == ',') { ++p_; continue; }
                if (*p_ == ']') { ++p_; return true; }
                return fail("expected ',' or ']'");
            }
        }
        if (c == '"') {
            out.type = Json::String;
            return parseString(out.str);
        }
        if (c == 't' && end_ - p_ >= 4 && std::string(p_, 4) == "true") {
            p_ += 4; out.type = Json::Bool; out.boolean = true; return true;
        }
        if (c == 'f' && end_ - p_ >= 5 && std::string(p_, 5) == "false") {
            p_ += 5; out.type = Json::Bool; out.boolean = false; return true;
        }
        if (c == 'n' && end_ - p_ >= 4 && std::string(p_, 4) == "null") {
            p_ += 4; out.type = Json::Null; return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            char* numEnd = nullptr;
            const std::string tmp(p_, static_cast<size_t>(end_ - p_));
            out.number = std::strtod(tmp.c_str(), &numEnd);
            if (numEnd == tmp.c_str()) return fail("bad number");
            p_ += (numEnd - tmp.c_str());
            out.type = Json::Number;
            return true;
        }
        return fail("unexpected character");
    }
};

inline bool parseJson(const std::string& text, Json& out, std::string* error = nullptr) {
    JsonParser parser(text);
    bool ok = parser.parse(out);
    if (!ok && error) *error = parser.error();
    return ok;
}

} // namespace zw
