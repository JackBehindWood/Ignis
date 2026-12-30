#pragma once

#include <Ignis/Foundation/Foundation.h>

namespace Ignis
{

// What a role's providers and its stand-in declare in slots/<header>, and how many registers they get for it.
struct RoleShader
{
    const char* header;
    uint32_t    textures;
    uint32_t    buffers;
};

struct ShadowRole
{
    static constexpr RoleShader k_shader{"Shadow.hlsl", 8, 1};
};
struct MediaRole
{
    static constexpr RoleShader k_shader{"Media.hlsl", 8, 2};
};
struct IndirectRole
{
    static constexpr RoleShader k_shader{"Indirect.hlsl", 16, 4};
};
struct ResolveRole
{
};
struct PostRole
{
};

} // namespace Ignis
