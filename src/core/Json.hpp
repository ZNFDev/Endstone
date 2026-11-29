#pragma once
// Minimal JSON reader for the resource pack's blockstates/ and models/ files. Read-only, no dependencies.
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace mc {

struct Json {
    enum class Type { Null, Bool, Number, String, Array, Object } type = Type::Null;
    bool b = false;
    double num = 0.0;
    std::string str;
    std::vector<Json> arr;
    std::vector<std::pair<std::string, Json>> obj;  // keeps file order (variant order matters)

    bool isNull() const { return type == Type::Null; }
    bool isObject() const { return type == Type::Object; }
    bool isArray() const { return type == Type::Array; }
    bool isString() const { return type == Type::String; }
    bool isNumber() const { return type == Type::Number; }

    const Json* find(const std::string& key) const {
        if (type != Type::Object) return nullptr;
        for (const auto& [k, v] : obj)
            if (k == key) return &v;
        return nullptr;
    }
    const Json& operator[](const std::string& key) const {
        static const Json kNull;
        const Json* j = find(key);
        return j ? *j : kNull;
    }
    double number(double def = 0.0) const { return type == Type::Number ? num : def; }
    bool boolean(bool def = false) const { return type == Type::Bool ? b : def; }
    const std::string& string() const { return str; }

    // Parses text; returns a Null value on malformed input.
    static Json parse(const std::string& text) {
        Parser p{text.c_str(), text.c_str() + text.size()};
        Json out;
        if (!p.value(out)) return Json{};
        return out;
    }

private:
    struct Parser {
        const char* p;
        const char* end;
        void ws() {
            while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p;
        }
        bool lit(const char* s) {
            const char* q = p;
            while (*s) {
                if (q >= end || *q != *s) return false;
                ++q; ++s;
            }
            p = q;
            return true;
        }
        bool stringValue(std::string& out) {
            if (p >= end || *p != '"') return false;
            ++p;
            while (p < end && *p != '"') {
                if (*p == '\\' && p + 1 < end) {
                    ++p;
                    switch (*p) {
                        case 'n': out += '\n'; break;
                        case 't': out += '\t'; break;
                        case 'u': out += '?'; p += (end - p > 4) ? 4 : 0; break;  // not needed for model files
                        default: out += *p;
                    }
                    ++p;
                } else {
                    out += *p++;
                }
            }
            if (p >= end) return false;
            ++p;
            return true;
        }
        bool value(Json& out) {
            ws();
            if (p >= end) return false;
            const char c = *p;
            if (c == '{') {
                out.type = Type::Object;
                ++p;
                ws();
                if (p < end && *p == '}') { ++p; return true; }
                for (;;) {
                    ws();
                    std::string key;
                    if (!stringValue(key)) return false;
                    ws();
                    if (p >= end || *p != ':') return false;
                    ++p;
                    Json v;
                    if (!value(v)) return false;
                    out.obj.emplace_back(std::move(key), std::move(v));
                    ws();
                    if (p < end && *p == ',') { ++p; continue; }
                    if (p < end && *p == '}') { ++p; return true; }
                    return false;
                }
            }
            if (c == '[') {
                out.type = Type::Array;
                ++p;
                ws();
                if (p < end && *p == ']') { ++p; return true; }
                for (;;) {
                    Json v;
                    if (!value(v)) return false;
                    out.arr.push_back(std::move(v));
                    ws();
                    if (p < end && *p == ',') { ++p; continue; }
                    if (p < end && *p == ']') { ++p; return true; }
                    return false;
                }
            }
            if (c == '"') { out.type = Type::String; return stringValue(out.str); }
            if (lit("true")) { out.type = Type::Bool; out.b = true; return true; }
            if (lit("false")) { out.type = Type::Bool; out.b = false; return true; }
            if (lit("null")) { out.type = Type::Null; return true; }
            char* e = nullptr;
            const std::string tmp(p, static_cast<size_t>(std::min<long>(end - p, 64)));
            const double d = std::strtod(tmp.c_str(), &e);
            if (e == tmp.c_str()) return false;
            p += e - tmp.c_str();
            out.type = Type::Number;
            out.num = d;
            return true;
        }
    };
};

}  // namespace mc
