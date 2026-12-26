#pragma once
#include <cstdio>
#include <cstdlib>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

// Minimal JSON value/parser/writer for UTF-8 config files.
struct Json {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool b = false;
    double num = 0;
    std::string str;
    std::vector<Json> arr;
    std::map<std::string, Json> obj;

    bool has(const std::string& k) const { return type == Object && obj.count(k) > 0; }
    const Json& at(const std::string& k) const {
        static const Json nullVal;
        if (type != Object) return nullVal;
        auto it = obj.find(k);
        return it == obj.end() ? nullVal : it->second;
    }
    int as_int(int def = 0) const { return type == Number ? (int)num : def; }
    bool as_bool(bool def = false) const { return type == Bool ? b : def; }
    std::string as_string(const std::string& def = "") const { return type == String ? str : def; }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& s) : s_(s) {}
    Json parse() {
        skip();
        Json v = value();
        return v;
    }
private:
    const std::string& s_;
    size_t p_ = 0;
    void skip() { while (p_ < s_.size() && (s_[p_] == ' ' || s_[p_] == '\n' || s_[p_] == '\r' || s_[p_] == '\t')) ++p_; }
    char peek() { skip(); return p_ < s_.size() ? s_[p_] : '\0'; }
    char get() { skip(); return p_ < s_.size() ? s_[p_++] : '\0'; }
    void expect(char c) { if (get() != c) throw std::runtime_error("JSON syntax error"); }

    std::string parse_string() {
        expect('"');
        std::string out;
        while (p_ < s_.size()) {
            char c = s_[p_++];
            if (c == '"') return out;
            if (c == '\\' && p_ < s_.size()) {
                char e = s_[p_++];
                switch (e) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        if (p_ + 4 > s_.size()) break;
                        unsigned code = (unsigned)strtoul(s_.substr(p_, 4).c_str(), nullptr, 16);
                        p_ += 4;
                        if (code < 0x80) out += (char)code;
                        else if (code < 0x800) {
                            out += (char)(0xC0 | (code >> 6));
                            out += (char)(0x80 | (code & 0x3F));
                        } else {
                            out += (char)(0xE0 | (code >> 12));
                            out += (char)(0x80 | ((code >> 6) & 0x3F));
                            out += (char)(0x80 | (code & 0x3F));
                        }
                        break;
                    }
                    default: out += e; break;
                }
            } else out += c;
        }
        throw std::runtime_error("Unterminated JSON string");
    }

    Json value() {
        char c = peek();
        Json v;
        if (c == '"') { v.type = Json::String; v.str = parse_string(); }
        else if (c == '{') {
            v.type = Json::Object;
            get();
            if (peek() == '}') { get(); return v; }
            while (true) {
                std::string k = parse_string();
                expect(':');
                v.obj[k] = value();
                char sep = get();
                if (sep == '}') break;
                if (sep != ',') throw std::runtime_error("JSON object error");
            }
        } else if (c == '[') {
            v.type = Json::Array;
            get();
            if (peek() == ']') { get(); return v; }
            while (true) {
                v.arr.push_back(value());
                char sep = get();
                if (sep == ']') break;
                if (sep != ',') throw std::runtime_error("JSON array error");
            }
        } else if (c == 't' || c == 'f') {
            v.type = Json::Bool;
            v.b = (get() == 't');
            while (p_ < s_.size() && (s_[p_] == 'r' || s_[p_] == 'u' || s_[p_] == 'e' || s_[p_] == 'a' || s_[p_] == 'l' || s_[p_] == 's')) ++p_;
        } else if (c == 'n') {
            v.type = Json::Null;
            while (p_ < s_.size() && (s_[p_] == 'u' || s_[p_] == 'l')) ++p_;
        } else if (c == '-' || (c >= '0' && c <= '9')) {
            v.type = Json::Number;
            const char* start = s_.c_str() + p_;
            char* end = nullptr;
            v.num = strtod(start, &end);
            p_ = (size_t)(end - s_.c_str());
        } else throw std::runtime_error("JSON value error");
        return v;
    }
};

inline std::string json_escape(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else out += (char)c;
        }
    }
    return out + "\"";
}
