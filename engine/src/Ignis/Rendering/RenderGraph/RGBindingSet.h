#pragma once

#include <Ignis/Foundation/Array.h>
#include "RGResource.h"

namespace Ignis
{
class GRIBuffer;
}

namespace Ignis
{

// A graph resource under the name shaders read it by. The name must outlive the set.
struct RGBinding
{
    const char*     name = nullptr;
    RGTextureHandle texture;
    RGBufferHandle  buffer;
    GRIBuffer*      constants = nullptr; // written this frame, no dependency of the graph
    uint32_t        offset    = 0;
};

// What a stage publishes for others to read without knowing what it is.
class RGBindingSet
{
public:
    static constexpr uint32_t k_capacity = 32;

    void add(const char* name, RGTextureHandle texture)
    {
        if (texture.is_valid())
        {
            push({name, texture, {}});
        }
    }

    void add(const char* name, RGBufferHandle buffer)
    {
        if (buffer.is_valid())
        {
            push({name, {}, buffer});
        }
    }

    void add(const char* name, GRIBuffer* constants, uint32_t offset)
    {
        push({name, {}, {}, constants, offset});
    }

    const RGBinding* begin() const
    {
        return m_bindings.data();
    }
    const RGBinding* end() const
    {
        return m_bindings.data() + m_count;
    }
    uint32_t size() const
    {
        return m_count;
    }
    void clear()
    {
        m_count = 0;
    }

private:
    void push(const RGBinding& binding)
    {
        IG_CORE_ASSERT(m_count < k_capacity, "RGBindingSet is full");
        IG_CORE_ASSERT(std::none_of(begin(), end(),
                                    [&](const RGBinding& other) { return StringView(other.name) == binding.name; }),
                       "RGBindingSet: two resources under one name");
        m_bindings[m_count++] = binding;
    }

    Array<RGBinding, k_capacity> m_bindings{};
    uint32_t                     m_count = 0;
};

} // namespace Ignis
