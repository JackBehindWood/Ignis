#pragma once

namespace Ignis
{

// Strict RFC 8259 JSON. glTF needs it: yaml-cpp rejects surrogate pair escapes and accepts invalid JSON.
struct JsonValue
{
    enum class Type : uint8_t
    {
        Null,
        Boolean,
        Number,
        String,
        Array,
        Object,
    };

    Type                                  type    = Type::Null;
    bool                                  boolean = false;
    double                                number  = 0.0;
    Ignis::String                         string;
    Vector<JsonValue>                     items; // array elements, or object values
    Vector<Ignis::String>                 keys;  // parallel to items for an object
    UnorderedMap<Ignis::String, uint32_t> lookup;

    const JsonValue* find(const Ignis::String& key) const
    {
        const auto it = lookup.find(key);
        return it == lookup.end() ? nullptr : &items[it->second];
    }
};

bool parse_json(StringView text, JsonValue& out, String& error);

} // namespace Ignis
