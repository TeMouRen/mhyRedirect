#pragma once

#include <charconv>
#include <cctype>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mini_json
{
class Value
{
public:
    enum class Type { Null, Boolean, Number, String, Array, Object };
    using Array = std::vector<Value>;
    using Object = std::map<std::string, Value, std::less<>>;

    Value() = default;
    explicit Value(bool value) : type_(Type::Boolean), boolean_(value) {}
    explicit Value(double value) : type_(Type::Number), number_(value) {}
    explicit Value(std::string value) : type_(Type::String), string_(std::move(value)) {}
    explicit Value(Array value) : type_(Type::Array), array_(std::move(value)) {}
    explicit Value(Object value) : type_(Type::Object), object_(std::move(value)) {}

    Type type() const { return type_; }
    bool boolean(bool fallback = false) const { return type_ == Type::Boolean ? boolean_ : fallback; }
    double number(double fallback = 0.0) const { return type_ == Type::Number ? number_ : fallback; }
    const std::string& string() const { return string_; }
    const Array& array() const { return array_; }
    const Object& object() const { return object_; }

    const Value* get(std::string_view key) const
    {
        if (type_ != Type::Object) return nullptr;
        auto it = object_.find(key);
        return it == object_.end() ? nullptr : &it->second;
    }

private:
    Type type_ = Type::Null;
    bool boolean_ = false;
    double number_ = 0.0;
    std::string string_;
    Array array_;
    Object object_;
};

class Parser
{
public:
    explicit Parser(std::string_view input) : input_(input) {}

    bool parse(Value& output, std::string& error)
    {
        skipWhitespace();
        if (!parseValue(output))
        {
            error = error_;
            return false;
        }
        skipWhitespace();
        if (position_ != input_.size())
        {
            fail("unexpected trailing data");
            error = error_;
            return false;
        }
        return true;
    }

private:
    bool parseValue(Value& output)
    {
        skipWhitespace();
        if (position_ >= input_.size()) return fail("expected a value");
        switch (input_[position_])
        {
        case '{': return parseObject(output);
        case '[': return parseArray(output);
        case '"': {
            std::string value;
            if (!parseString(value)) return false;
            output = Value(std::move(value));
            return true;
        }
        case 't': return parseLiteral("true", Value(true), output);
        case 'f': return parseLiteral("false", Value(false), output);
        case 'n': return parseLiteral("null", Value(), output);
        default: return parseNumber(output);
        }
    }

    bool parseObject(Value& output)
    {
        ++position_;
        Value::Object object;
        skipWhitespace();
        if (consume('}'))
        {
            output = Value(std::move(object));
            return true;
        }
        while (true)
        {
            std::string key;
            if (!parseString(key)) return false;
            skipWhitespace();
            if (!consume(':')) return fail("expected ':' after object key");
            Value value;
            if (!parseValue(value)) return false;
            object.insert_or_assign(std::move(key), std::move(value));
            skipWhitespace();
            if (consume('}')) break;
            if (!consume(',')) return fail("expected ',' or '}' in object");
            skipWhitespace();
        }
        output = Value(std::move(object));
        return true;
    }

    bool parseArray(Value& output)
    {
        ++position_;
        Value::Array array;
        skipWhitespace();
        if (consume(']'))
        {
            output = Value(std::move(array));
            return true;
        }
        while (true)
        {
            Value value;
            if (!parseValue(value)) return false;
            array.push_back(std::move(value));
            skipWhitespace();
            if (consume(']')) break;
            if (!consume(',')) return fail("expected ',' or ']' in array");
            skipWhitespace();
        }
        output = Value(std::move(array));
        return true;
    }

    bool parseString(std::string& output)
    {
        skipWhitespace();
        if (!consume('"')) return fail("expected a string");
        output.clear();
        while (position_ < input_.size())
        {
            const char current = input_[position_++];
            if (current == '"') return true;
            if (static_cast<unsigned char>(current) < 0x20) return fail("control character in string");
            if (current != '\\')
            {
                output.push_back(current);
                continue;
            }
            if (position_ >= input_.size()) return fail("unfinished string escape");
            const char escaped = input_[position_++];
            switch (escaped)
            {
            case '"': output.push_back('"'); break;
            case '\\': output.push_back('\\'); break;
            case '/': output.push_back('/'); break;
            case 'b': output.push_back('\b'); break;
            case 'f': output.push_back('\f'); break;
            case 'n': output.push_back('\n'); break;
            case 'r': output.push_back('\r'); break;
            case 't': output.push_back('\t'); break;
            case 'u': {
                uint32_t codepoint = 0;
                if (!parseHex4(codepoint)) return false;
                appendUtf8(output, codepoint);
                break;
            }
            default: return fail("invalid string escape");
            }
        }
        return fail("unterminated string");
    }

    bool parseHex4(uint32_t& value)
    {
        if (position_ + 4 > input_.size()) return fail("unfinished unicode escape");
        value = 0;
        for (int i = 0; i < 4; ++i)
        {
            const char c = input_[position_++];
            value <<= 4;
            if (c >= '0' && c <= '9') value |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') value |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') value |= static_cast<uint32_t>(c - 'A' + 10);
            else return fail("invalid unicode escape");
        }
        return true;
    }

    static void appendUtf8(std::string& output, uint32_t value)
    {
        if (value <= 0x7F) output.push_back(static_cast<char>(value));
        else if (value <= 0x7FF)
        {
            output.push_back(static_cast<char>(0xC0 | (value >> 6)));
            output.push_back(static_cast<char>(0x80 | (value & 0x3F)));
        }
        else
        {
            output.push_back(static_cast<char>(0xE0 | (value >> 12)));
            output.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3F)));
            output.push_back(static_cast<char>(0x80 | (value & 0x3F)));
        }
    }

    bool parseNumber(Value& output)
    {
        const size_t start = position_;
        if (position_ < input_.size() && input_[position_] == '-') ++position_;
        if (position_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[position_])))
            return fail("expected a value");
        while (position_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[position_]))) ++position_;
        if (position_ < input_.size() && input_[position_] == '.')
        {
            ++position_;
            while (position_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[position_]))) ++position_;
        }
        if (position_ < input_.size() && (input_[position_] == 'e' || input_[position_] == 'E'))
        {
            ++position_;
            if (position_ < input_.size() && (input_[position_] == '+' || input_[position_] == '-')) ++position_;
            while (position_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[position_]))) ++position_;
        }
        std::string text(input_.substr(start, position_ - start));
        char* end = nullptr;
        const double number = std::strtod(text.c_str(), &end);
        if (end == text.c_str() || *end != '\0') return fail("invalid number");
        output = Value(number);
        return true;
    }

    bool parseLiteral(std::string_view literal, Value value, Value& output)
    {
        if (input_.substr(position_, literal.size()) != literal) return fail("invalid literal");
        position_ += literal.size();
        output = std::move(value);
        return true;
    }

    bool consume(char expected)
    {
        if (position_ < input_.size() && input_[position_] == expected)
        {
            ++position_;
            return true;
        }
        return false;
    }

    void skipWhitespace()
    {
        while (position_ < input_.size() && std::isspace(static_cast<unsigned char>(input_[position_]))) ++position_;
    }

    bool fail(const char* message)
    {
        if (error_.empty()) error_ = std::string(message) + " at byte " + std::to_string(position_);
        return false;
    }

    std::string_view input_;
    size_t position_ = 0;
    std::string error_;
};

inline bool Parse(std::string_view input, Value& output, std::string& error)
{
    return Parser(input).parse(output, error);
}
}
