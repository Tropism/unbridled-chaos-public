#include "core/Json.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace uc {

namespace {

const Json kNull;

void writeString(std::string& out, const std::string& text) {
    out += '"';
    for (unsigned char c : text) {
        switch (c) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (c < 0x20) {
                char escape[8];
                snprintf(escape, sizeof(escape), "\\u%04x", c);
                out += escape;
            } else {
                out += static_cast<char>(c);
            }
        }
    }
    out += '"';
}

void writeNumber(std::string& out, double value) {
    if (!std::isfinite(value)) {  // JSON has no way to write these
        out += "null";
        return;
    }
    if (value == std::floor(value) && std::fabs(value) < 1e15) {
        char text[32];
        snprintf(text, sizeof(text), "%.0f", value);
        out += text;
        return;
    }
    // The shortest text that reads back as exactly this number: 15 digits if that is enough, else 17.
    char text[40];
    snprintf(text, sizeof(text), "%.15g", value);
    if (std::strtod(text, nullptr) != value) snprintf(text, sizeof(text), "%.17g", value);
    out += text;
}

class Parser {
public:
    Parser(std::string_view text, std::string& error) : text_(text), error_(error) {}

    bool document(Json& out) {
        // Some editors (Notepad among them) start a UTF-8 file with a byte-order mark. It is not part of the text.
        if (text_.substr(0, 3) == "\xEF\xBB\xBF") at_ = 3;
        skipSpace();
        if (!value(out, 0)) return false;
        skipSpace();
        if (at_ != text_.size()) return fail("unexpected text after the end");
        return true;
    }

private:
    bool fail(const char* what) {
        if (error_.empty()) {
            size_t line = 1;
            for (size_t i = 0; i < at_ && i < text_.size(); ++i)
                if (text_[i] == '\n') ++line;
            error_ = "line " + std::to_string(line) + ": " + what;
        }
        return false;
    }
    void skipSpace() {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t' || text_[at_] == '\n' || text_[at_] == '\r')) ++at_;
    }
    bool word(std::string_view w) {
        if (text_.substr(at_, w.size()) != w) return false;
        at_ += w.size();
        return true;
    }

    bool value(Json& out, int depth) {
        if (depth > 64) return fail("nested too deeply");
        if (at_ >= text_.size()) return fail("unexpected end");
        char c = text_[at_];
        if (c == '{') return object(out, depth);
        if (c == '[') return array(out, depth);
        if (c == '"') {
            std::string s;
            if (!string(s)) return false;
            out = Json(std::move(s));
            return true;
        }
        if (word("true")) {
            out = Json(true);
            return true;
        }
        if (word("false")) {
            out = Json(false);
            return true;
        }
        if (word("null")) {
            out = Json();
            return true;
        }
        return number(out);
    }

    bool number(Json& out) {
        size_t start = at_;
        while (at_ < text_.size() && (std::isdigit(static_cast<unsigned char>(text_[at_])) || text_[at_] == '-' || text_[at_] == '+' ||
                                      text_[at_] == '.' || text_[at_] == 'e' || text_[at_] == 'E'))
            ++at_;
        if (at_ == start) return fail("expected a value");
        std::string digits(text_.substr(start, at_ - start));
        char* end = nullptr;
        double v = std::strtod(digits.c_str(), &end);
        if (*end != '\0' || !std::isfinite(v)) {
            at_ = start;
            return fail("not a number");
        }
        out = Json(v);
        return true;
    }

    bool string(std::string& out) {
        ++at_;  // the opening quote
        while (at_ < text_.size()) {
            char c = text_[at_++];
            if (c == '"') return true;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (at_ >= text_.size()) break;
            char e = text_[at_++];
            switch (e) {
            case '"':
                out += '"';
                break;
            case '\\':
                out += '\\';
                break;
            case '/':
                out += '/';
                break;
            case 'n':
                out += '\n';
                break;
            case 'r':
                out += '\r';
                break;
            case 't':
                out += '\t';
                break;
            case 'b':
                out += '\b';
                break;
            case 'f':
                out += '\f';
                break;
            case 'u': {
                if (at_ + 4 > text_.size()) return fail("unfinished \\u escape");
                unsigned code = 0;
                for (int i = 0; i < 4; ++i) {
                    char h = text_[at_++];
                    code <<= 4;
                    if (h >= '0' && h <= '9')
                        code |= static_cast<unsigned>(h - '0');
                    else if (h >= 'a' && h <= 'f')
                        code |= static_cast<unsigned>(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F')
                        code |= static_cast<unsigned>(h - 'A' + 10);
                    else
                        return fail("bad \\u escape");
                }
                // As UTF-8 (escapes above U+FFFF, written as pairs, are not needed for scene files).
                if (code < 0x80) {
                    out += static_cast<char>(code);
                } else if (code < 0x800) {
                    out += static_cast<char>(0xC0 | (code >> 6));
                    out += static_cast<char>(0x80 | (code & 0x3F));
                } else {
                    out += static_cast<char>(0xE0 | (code >> 12));
                    out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                    out += static_cast<char>(0x80 | (code & 0x3F));
                }
                break;
            }
            default:
                return fail("unknown escape in a string");
            }
        }
        return fail("a string is missing its closing quote");
    }

    bool array(Json& out, int depth) {
        ++at_;
        out = Json::array();
        skipSpace();
        if (at_ < text_.size() && text_[at_] == ']') {
            ++at_;
            return true;
        }
        for (;;) {
            Json item;
            skipSpace();
            if (!value(item, depth + 1)) return false;
            out.push(std::move(item));
            skipSpace();
            if (at_ < text_.size() && text_[at_] == ',') {
                ++at_;
                continue;
            }
            if (at_ < text_.size() && text_[at_] == ']') {
                ++at_;
                return true;
            }
            return fail("expected , or ] in a list");
        }
    }

    bool object(Json& out, int depth) {
        ++at_;
        out = Json::object();
        skipSpace();
        if (at_ < text_.size() && text_[at_] == '}') {
            ++at_;
            return true;
        }
        for (;;) {
            skipSpace();
            if (at_ >= text_.size() || text_[at_] != '"') return fail("expected a name in quotes");
            std::string name;
            if (!string(name)) return false;
            skipSpace();
            if (at_ >= text_.size() || text_[at_] != ':') return fail("expected : after a name");
            ++at_;
            skipSpace();
            Json member;
            if (!value(member, depth + 1)) return false;
            out.set(std::move(name), std::move(member));
            skipSpace();
            if (at_ < text_.size() && text_[at_] == ',') {
                ++at_;
                continue;
            }
            if (at_ < text_.size() && text_[at_] == '}') {
                ++at_;
                return true;
            }
            return fail("expected , or } in an object");
        }
    }

    std::string_view text_;
    std::string& error_;
    size_t at_ = 0;
};

}  // namespace

const Json& Json::operator[](std::string_view name) const {
    for (const auto& m : members_)
        if (m.first == name) return m.second;
    return kNull;
}

bool Json::has(std::string_view name) const {
    for (const auto& m : members_)
        if (m.first == name) return true;
    return false;
}

Json& Json::set(std::string name, Json value) {
    if (type_ == Type::Null) type_ = Type::Object;
    for (auto& m : members_) {
        if (m.first == name) {
            m.second = std::move(value);
            return *this;
        }
    }
    members_.emplace_back(std::move(name), std::move(value));
    return *this;
}

Json& Json::push(Json value) {
    if (type_ == Type::Null) type_ = Type::Array;
    items_.push_back(std::move(value));
    return *this;
}

std::string Json::write() const {
    std::string out;
    writeTo(out, 0);
    out += '\n';
    return out;
}

void Json::writeTo(std::string& out, int indent) const {
    const std::string pad(static_cast<size_t>(indent) * 2, ' ');
    switch (type_) {
    case Type::Null:
        out += "null";
        break;
    case Type::Bool:
        out += bool_ ? "true" : "false";
        break;
    case Type::Number:
        writeNumber(out, number_);
        break;
    case Type::String:
        writeString(out, string_);
        break;
    case Type::Array:
        if (items_.empty()) {
            out += "[]";
            break;
        }
        out += "[\n";
        for (size_t i = 0; i < items_.size(); ++i) {
            out += pad + "  ";
            items_[i].writeTo(out, indent + 1);
            out += i + 1 < items_.size() ? ",\n" : "\n";
        }
        out += pad + "]";
        break;
    case Type::Object:
        if (members_.empty()) {
            out += "{}";
            break;
        }
        out += "{\n";
        for (size_t i = 0; i < members_.size(); ++i) {
            out += pad + "  ";
            writeString(out, members_[i].first);
            out += ": ";
            members_[i].second.writeTo(out, indent + 1);
            out += i + 1 < members_.size() ? ",\n" : "\n";
        }
        out += pad + "}";
        break;
    }
}

bool Json::parse(std::string_view text, Json& out, std::string& error) {
    error.clear();
    Json parsed;
    Parser parser(text, error);
    if (!parser.document(parsed)) {
        out = Json();
        return false;
    }
    out = std::move(parsed);
    return true;
}

}  // namespace uc
