#include "igpch.h"
#include "Json.h"

#include <charconv>

namespace Ignis
{

namespace
{

constexpr int k_max_depth = 128;

struct JsonParser
{
    StringView  text;
    size_t      at    = 0;
    const char* error = nullptr;

    bool fail(const char* message)
    {
        if (!error)
        {
            error = message;
        }
        return false;
    }

    void skip_space()
    {
        while (at < text.size() && (text[at] == ' ' || text[at] == '\t' || text[at] == '\n' || text[at] == '\r'))
        {
            ++at;
        }
    }

    bool take(char c)
    {
        if (at < text.size() && text[at] == c)
        {
            ++at;
            return true;
        }
        return false;
    }

    bool digits()
    {
        const size_t start = at;
        while (at < text.size() && text[at] >= '0' && text[at] <= '9')
        {
            ++at;
        }
        return at > start;
    }

    bool number(double& out)
    {
        const size_t start = at;
        take('-');
        if (!take('0') && !digits())
        {
            return fail("expected a value");
        }
        if (take('.') && !digits())
        {
            return fail("digits must follow the decimal point");
        }
        if (take('e') || take('E'))
        {
            if (!take('+'))
            {
                take('-');
            }
            if (!digits())
            {
                return fail("digits must follow the exponent");
            }
        }
        // strtod rather than from_chars: libc++ on macOS lacks the floating point overloads.
        const String token(text.substr(start, at - start));
        out = std::strtod(token.c_str(), nullptr);
        return std::isfinite(out) || fail("number out of range");
    }

    bool hex4(uint32_t& out)
    {
        if (at + 4 > text.size())
        {
            return fail("truncated \\u escape");
        }
        const auto [end, code] = std::from_chars(text.data() + at, text.data() + at + 4, out, 16);
        if (code != std::errc{} || end != text.data() + at + 4)
        {
            return fail("invalid \\u escape");
        }
        at += 4;
        return true;
    }

    static void append_utf8(String& out, uint32_t c)
    {
        if (c < 0x80)
        {
            out += static_cast<char>(c);
            return;
        }
        const int extra = c < 0x800 ? 1 : (c < 0x10000 ? 2 : 3);
        out += static_cast<char>((0xF00 >> (extra + 1) & 0xFF) | (c >> (6 * extra)));
        for (int i = extra - 1; i >= 0; --i)
        {
            out += static_cast<char>(0x80 | ((c >> (6 * i)) & 0x3F));
        }
    }

    bool string(String& out)
    {
        if (!take('"'))
        {
            return fail("expected a string");
        }
        while (at < text.size())
        {
            const char c = text[at++];
            if (c == '"')
            {
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20)
            {
                return fail("control character in a string");
            }
            if (c != '\\')
            {
                out += c;
                continue;
            }
            if (at >= text.size())
            {
                break;
            }
            switch (text[at++])
            {
                case '"':
                    out += '"';
                    break;
                case '\\':
                    out += '\\';
                    break;
                case '/':
                    out += '/';
                    break;
                case 'b':
                    out += '\b';
                    break;
                case 'f':
                    out += '\f';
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
                case 'u':
                {
                    uint32_t code = 0;
                    if (!hex4(code))
                    {
                        return false;
                    }
                    if (code >= 0xD800 && code < 0xDC00)
                    {
                        uint32_t low = 0;
                        if (!take('\\') || !take('u') || !hex4(low) || low < 0xDC00 || low > 0xDFFF)
                        {
                            return fail("unpaired surrogate");
                        }
                        code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                    }
                    else if (code >= 0xDC00 && code <= 0xDFFF)
                    {
                        return fail("unpaired surrogate");
                    }
                    append_utf8(out, code);
                    break;
                }
                default:
                    return fail("invalid escape");
            }
        }
        return fail("unterminated string");
    }

    bool word(StringView expected)
    {
        if (text.substr(at, expected.size()) != expected)
        {
            return fail("expected a value");
        }
        at += expected.size();
        return true;
    }

    bool value(JsonValue& out, int depth)
    {
        if (depth > k_max_depth)
        {
            return fail("nested too deeply");
        }
        skip_space();
        if (at >= text.size())
        {
            return fail("unexpected end");
        }
        const char c = text[at];
        if (c == '{' || c == '[')
        {
            ++at;
            const bool object = c == '{';
            const char close  = object ? '}' : ']';
            out.type          = object ? JsonValue::Type::Object : JsonValue::Type::Array;
            skip_space();
            if (take(close))
            {
                return true;
            }
            while (true)
            {
                if (object)
                {
                    skip_space();
                    String key;
                    if (!string(key))
                    {
                        return false;
                    }
                    if (!out.lookup.emplace(key, static_cast<uint32_t>(out.items.size())).second)
                    {
                        return fail("duplicate key");
                    }
                    out.keys.push_back(std::move(key));
                    skip_space();
                    if (!take(':'))
                    {
                        return fail("expected ':'");
                    }
                }
                if (!value(out.items.emplace_back(), depth + 1))
                {
                    return false;
                }
                skip_space();
                if (take(close))
                {
                    return true;
                }
                if (!take(','))
                {
                    return fail("expected ',' or a closing bracket");
                }
            }
        }
        if (c == '"')
        {
            out.type = JsonValue::Type::String;
            return string(out.string);
        }
        if (c == 't' || c == 'f')
        {
            out.type    = JsonValue::Type::Boolean;
            out.boolean = c == 't';
            return word(c == 't' ? "true" : "false");
        }
        if (c == 'n')
        {
            return word("null");
        }
        out.type = JsonValue::Type::Number;
        return number(out.number);
    }
};

} // namespace

bool parse_json(StringView text, JsonValue& out, String& error)
{
    JsonParser parser{text};
    out = {};
    if (parser.value(out, 0))
    {
        parser.skip_space();
        if (parser.at != text.size())
        {
            parser.fail("unexpected data after the value");
        }
    }
    if (parser.error)
    {
        error = String(parser.error) + " at byte " + std::to_string(parser.at);
        return false;
    }
    return true;
}

} // namespace Ignis
