#pragma once
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace uc {

// A small JSON reader and writer, enough for scene files. Numbers are doubles and are written with
// every digit, so a deep-zoom coordinate comes back exactly as it was saved.
class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Json() = default;
    Json(bool value) : type_(Type::Bool), bool_(value) {}
    Json(double value) : type_(Type::Number), number_(value) {}
    Json(int value) : type_(Type::Number), number_(value) {}
    Json(const char* value) : type_(Type::String), string_(value) {}
    Json(std::string value) : type_(Type::String), string_(std::move(value)) {}
    static Json array() {
        Json j;
        j.type_ = Type::Array;
        return j;
    }
    static Json object() {
        Json j;
        j.type_ = Type::Object;
        return j;
    }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isObject() const { return type_ == Type::Object; }
    bool isArray() const { return type_ == Type::Array; }

    // The value, or the fallback if this is not that kind of value.
    bool asBool(bool fallback = false) const { return type_ == Type::Bool ? bool_ : fallback; }
    double asNumber(double fallback = 0.0) const { return type_ == Type::Number ? number_ : fallback; }
    const std::string& asString() const { return string_; }  // empty unless a string

    // ---- Objects: members keep the order they were added in ----
    // The member with this name, or a null value if there is none (or this is not an object).
    const Json& operator[](std::string_view name) const;
    bool has(std::string_view name) const;
    // Sets a member, replacing one of the same name. Turns a null value into an object.
    Json& set(std::string name, Json value);
    const std::vector<std::pair<std::string, Json>>& members() const { return members_; }

    // ---- Arrays ----
    Json& push(Json value);  // turns a null value into an array
    const std::vector<Json>& items() const { return items_; }

    // Text, indented two spaces a level.
    std::string write() const;
    // Reads text. On failure returns false and says where and why in `error`; `out` is left null.
    static bool parse(std::string_view text, Json& out, std::string& error);

private:
    void writeTo(std::string& out, int indent) const;

    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    std::vector<Json> items_;
    std::vector<std::pair<std::string, Json>> members_;
};

}  // namespace uc
