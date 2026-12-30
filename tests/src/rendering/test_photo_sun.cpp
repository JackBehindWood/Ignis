#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Lighting/PhotoSun.h"
#include "Assets/IBLBaker.h"

#include <numbers>

using namespace Ignis;

namespace
{

constexpr float k_pi = std::numbers::pi_v<float>;

// As equirect_uv() reads a picture.
Math::Vec3f texel_direction(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    const float phi   = ((x + 0.5f) / w - 0.5f) * 2.0f * k_pi;
    const float theta = (0.5f - (y + 0.5f) / h) * k_pi;
    return {-Math::cos(theta) * Math::cos(phi), Math::sin(theta), Math::cos(theta) * Math::sin(phi)};
}

float texel_solid_angle(uint32_t y, uint32_t w, uint32_t h)
{
    return 2.0f * k_pi / w * (k_pi / h) * Math::cos((0.5f - (y + 0.5f) / h) * k_pi);
}

struct Picture
{
    uint32_t      width  = 1024;
    uint32_t      height = 512;
    Vector<float> rgba;

    explicit Picture(Math::Vec3f sky)
    {
        for (uint32_t i = 0; i < width * height; ++i)
        {
            rgba.insert(rgba.end(), {sky.x, sky.y, sky.z, 1.0f});
        }
    }

    // What it sends onto a surface from each direction, summed over the sphere.
    Math::Vec3f total() const
    {
        Math::Vec3f sum = Math::Vec3f::zero();
        for (uint32_t y = 0; y < height; ++y)
        {
            for (uint32_t x = 0; x < width; ++x)
            {
                const float* p = &rgba[(y * width + x) * 4];
                sum += Math::Vec3f{p[0], p[1], p[2]} * texel_solid_angle(y, width, height);
            }
        }
        return sum;
    }

    void disc(Math::Vec3f towards, float degrees, Math::Vec3f value)
    {
        for (uint32_t y = 0; y < height; ++y)
        {
            for (uint32_t x = 0; x < width; ++x)
            {
                if (Math::dot(texel_direction(x, y, width, height), towards) > Math::cos(Math::radians(degrees)))
                {
                    float* p = &rgba[(y * width + x) * 4];
                    p[0]     = value.x;
                    p[1]     = value.y;
                    p[2]     = value.z;
                }
            }
        }
    }
};

// A flat Radiance file: a byte of mantissa per channel over a shared exponent.
void write_hdr(const Path& file, const Picture& picture)
{
    std::ofstream out(file, std::ios::binary);
    out << "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y " << picture.height << " +X " << picture.width << "\n";
    for (size_t i = 0; i < picture.rgba.size(); i += 4)
    {
        const float* p       = &picture.rgba[i];
        const float  largest = Math::max(p[0], Math::max(p[1], p[2]));
        char         rgbe[4] = {};
        if (largest > 0.0f)
        {
            int         exponent = 0;
            const float scale    = Math::frexp(largest, &exponent) * 256.0f / largest;
            for (int c = 0; c < 3; ++c)
            {
                rgbe[c] = static_cast<char>(static_cast<uint8_t>(p[c] * scale));
            }
            rgbe[3] = static_cast<char>(exponent + 128);
        }
        out.write(rgbe, 4);
    }
}

float degrees_between(Math::Vec3f a, Math::Vec3f b)
{
    return Math::degrees(Math::acos(Math::clamp(Math::dot(a, b), -1.0f, 1.0f)));
}

} // namespace

TEST_SUITE("PhotoSun")
{
    TEST_CASE("the_sun_is_found_where_it_is_painted_and_taken_out_once")
    {
        // High up, low down, and across the picture's edge.
        for (const Math::Vec3f towards :
             {Math::Vec3f{0.3f, 0.8f, 0.5f}, Math::Vec3f{-0.7f, 0.1f, 0.7f}, Math::Vec3f{1.0f, 0.5f, 0.0f}})
        {
            const Math::Vec3f direction = towards.normalized();
            const Math::Vec3f sky       = {0.4f, 0.5f, 0.8f};
            Picture           picture(sky);
            picture.disc(direction, 1.5f, {9000.0f, 8000.0f, 6000.0f});
            const Math::Vec3f before = picture.total();
            const Picture     whole  = picture;

            const Optional<PhotoSun> sun = take_photo_sun(picture.rgba.data(), picture.width, picture.height);
            REQUIRE(sun);
            CHECK(degrees_between(sun->direction, direction) < 0.5f);

            const Math::Vec3f added = whole.total() - Picture(sky).total();
            CHECK(sun->irradiance.x == doctest::Approx(added.x).epsilon(0.02).scale(0.0));
            CHECK(sun->irradiance.y == doctest::Approx(added.y).epsilon(0.02).scale(0.0));
            CHECK(sun->irradiance.z == doctest::Approx(added.z).epsilon(0.02).scale(0.0));

            // What is left and the sun together are what there was.
            const Math::Vec3f after = picture.total();
            CHECK(after.x + sun->irradiance.x == doctest::Approx(before.x).epsilon(0.001).scale(0.0));
            CHECK(after.z + sun->irradiance.z == doctest::Approx(before.z).epsilon(0.001).scale(0.0));
            CHECK(after.x == doctest::Approx(Picture(sky).total().x).epsilon(0.02).scale(0.0));
        }
    }

    TEST_CASE("a_sky_without_a_sun_is_left_alone")
    {
        Picture overcast({1.0f, 1.0f, 1.0f});
        overcast.disc({0.0f, 1.0f, 0.0f}, 40.0f, {3.0f, 3.0f, 3.0f});
        Picture window({0.05f, 0.05f, 0.05f});
        window.disc({0.0f, 0.3f, 1.0f}, 20.0f, {50.0f, 50.0f, 50.0f});
        Picture black({0.0f, 0.0f, 0.0f});
        for (Picture* picture : {&overcast, &window, &black})
        {
            const Vector<float> before = picture->rgba;
            CHECK_FALSE(take_photo_sun(picture->rgba.data(), picture->width, picture->height));
            CHECK(picture->rgba == before);
        }
    }

    TEST_CASE("a_sunless_bake_draws_the_sun_but_is_not_lit_by_it")
    {
        IgnisTests::init_renderer();
        const Math::Vec3f up = {0.0f, 1.0f, 0.0f};
        Picture           picture({0.5f, 0.5f, 0.5f});
        picture.disc(up, 3.0f, {2000.0f, 2000.0f, 2000.0f});
        const Path file = IgnisTests::make_temp_dir("photo_sun") / "noon.hdr";
        write_hdr(file, picture);
        IBLBaker baker;
        baker.init(Path(IG_ENGINE_SHADERS_DIR));

        // The middle of a cube's face, as linear red.
        const auto centre = [](const GRITexture2DPtr& cube, uint32_t size, uint32_t face)
        {
            Vector<uint8_t> bytes;
            RenderSystem::get_gri()->read_texture_sync(cube.get(), face, 0, bytes);
            __fp16 value = 0.0f;
            std::memcpy(&value, &bytes[(size / 2 * size + size / 2) * 8], sizeof(value));
            return static_cast<float>(value);
        };
        constexpr uint32_t k_up = 2;

        const IBLBakeResult plain = baker.bake_environment(file);
        CHECK_FALSE(plain.sun);
        CHECK(centre(plain.irradiance_cube, k_irradiance_size, k_up) > 1.0f);

        const IBLBakeResult sunless = baker.bake_environment(file, true);
        REQUIRE(sunless.sun);
        CHECK(degrees_between(sunless.sun->direction, up) < 0.5f);
        // Seen still, lighting no more: a face up gathers the sky around the sun and nothing else.
        CHECK(centre(sunless.env_cube, k_environment_size, k_up) > 1000.0f);
        // As the same sky bakes with nothing painted on it.
        write_hdr(file, Picture({0.5f, 0.5f, 0.5f}));
        const IBLBakeResult even = baker.bake_environment(file);
        CHECK(centre(sunless.irradiance_cube, k_irradiance_size, k_up) ==
              doctest::Approx(centre(even.irradiance_cube, k_irradiance_size, k_up)).epsilon(0.01).scale(0.0));
    }

    TEST_CASE("the_light_follows_the_photographed_sun_as_the_sky_turns")
    {
        IgnisTests::init_renderer();
        GlobalEngineCache& cache = Renderer::get_global_cache();
        const Math::Vec3f  photo = Math::Vec3f{0.5f, 0.6f, 0.3f}.normalized();
        const auto         cube  = [&]
        {
            GRITexture2DDesc desc;
            desc.width = desc.height = 4;
            desc.format              = GRIPixelFormat::RGBA8Unorm;
            desc.is_cubemap          = true;
            return create_shared<RenderTexture2D>(RenderSystem::get_gri()->create_cubemap(desc), 4u, 4u, desc.format);
        }();
        cache.environments().set(environment_name("noon.hdr", true),
                                 {cube, cube, cube, PhotoSun{photo, {1.0f, 1.0f, 1.0f}}});

        Scene  scene;
        Entity sky_entity                                       = scene.create_entity("sky");
        sky_entity.add_component<TransformComponent>().rotation = Math::view_rotation({1.0f, 0.0f, 1.0f});
        auto& sky                                               = sky_entity.add_component<SkyComponent>();
        sky.type                                                = SkyType::HDRI;
        sky.environment                                         = "noon.hdr";
        sky.sun_from_sky                                        = true;
        Entity light                                            = scene.create_entity("sun");
        light.add_component<DirectionalLightComponent>();
        IgnisTests::aim(light, {0.0f, -1.0f, 0.0f});

        SceneExtractor extractor;
        extractor.prepare(scene);
        const RenderScene& first = extractor.extract(scene, IgnisTests::look_from({}, {0.0f, 0.0f, 1.0f}));
        REQUIRE(first.lights.size() == 1);
        const Math::Vec3f towards = -first.lights.front().direction;
        CHECK(towards.y == doctest::Approx(photo.y));
        CHECK(degrees_between(towards, photo) > 10.0f);

        // The sky camera is turned into the picture's frame: looking at the light looks at the photographed sun.
        const RenderScene& second = extractor.extract(scene, IgnisTests::look_from({}, towards));
        const Math::Vec4f  f      = second.sky_camera.forward;
        CHECK(degrees_between(Math::Vec3f{f.x, f.y, f.z}.normalized(), photo) < 0.1f);

        sky.sun_from_sky = false;
        CHECK(extractor.extract(scene, IgnisTests::look_from({}, towards)).lights.front().direction.y ==
              doctest::Approx(-1.0f));
        cache.environments().clear();
    }
}
