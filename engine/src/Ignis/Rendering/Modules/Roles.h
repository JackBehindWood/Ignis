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
    static constexpr RoleShader k_shader{"Shadow.hlsl", 8, 4};
};
struct MediaRole
{
    static constexpr RoleShader k_shader{"Media.hlsl", 8, 2};
};
struct IndirectRole
{
    static constexpr RoleShader k_shader{"Indirect.hlsl", 16, 4};
};
struct WorldLightRole
{
    static constexpr RoleShader k_shader{"WorldLight.hlsl", 8, 2};
};
struct ResolveRole
{
};
struct PostRole
{
    static constexpr RoleShader k_shader{"Post.hlsl", 4, 1};
};

} // namespace Ignis
