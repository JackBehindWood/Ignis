#include <igpch.h>
#include "MetalResource.h"

#include "MetalDevice.h"
#include "MetalGRI.h"

#include <Metal/Metal.hpp>

namespace Ignis
{
static MTL::PixelFormat to_metal_pixel_format(GRIPixelFormat fmt)
{
    switch (fmt)
    {
        case GRIPixelFormat::RGBA8Unorm:
            return MTL::PixelFormatRGBA8Unorm;
        case GRIPixelFormat::BGRA8Unorm:
            return MTL::PixelFormatBGRA8Unorm;
        case GRIPixelFormat::RGBA16Float:
            return MTL::PixelFormatRGBA16Float;
        case GRIPixelFormat::Depth32Float:
            return MTL::PixelFormatDepth32Float;
        case GRIPixelFormat::RG16Float:
            return MTL::PixelFormatRG16Float;
        case GRIPixelFormat::RGBA8Unorm_sRGB:
            return MTL::PixelFormatRGBA8Unorm_sRGB;
        case GRIPixelFormat::RGB10A2Unorm:
            return MTL::PixelFormatRGB10A2Unorm;
        case GRIPixelFormat::R8Unorm:
            return MTL::PixelFormatR8Unorm;
        case GRIPixelFormat::R16Float:
            return MTL::PixelFormatR16Float;
        case GRIPixelFormat::R32Float:
            return MTL::PixelFormatR32Float;
        case GRIPixelFormat::Depth16Unorm:
            return MTL::PixelFormatDepth16Unorm;
        default:
            return MTL::PixelFormatBGRA8Unorm;
    }
}

static uint32_t bytes_per_pixel(GRIPixelFormat fmt)
{
    switch (fmt)
    {
        case GRIPixelFormat::RGBA8Unorm:
            return 4;
        case GRIPixelFormat::BGRA8Unorm:
            return 4;
        case GRIPixelFormat::RGBA16Float:
            return 8;
        case GRIPixelFormat::Depth32Float:
            return 4;
        case GRIPixelFormat::RG16Float:
            return 4;
        case GRIPixelFormat::R8Unorm:
            return 1;
        case GRIPixelFormat::R16Float:
        case GRIPixelFormat::Depth16Unorm:
            return 2;
        default:
            return 4;
    }
}

static uint32_t bytes_per_pixel_mtl(MTL::PixelFormat fmt)
{
    switch (fmt)
    {
        case MTL::PixelFormatRGBA8Unorm:
        case MTL::PixelFormatRGBA8Unorm_sRGB:
            return 4;
        case MTL::PixelFormatBGRA8Unorm:
            return 4;
        case MTL::PixelFormatRGBA16Float:
            return 8;
        case MTL::PixelFormatDepth32Float:
            return 4;
        case MTL::PixelFormatRG16Float:
            return 4;
        case MTL::PixelFormatR8Unorm:
            return 1;
        case MTL::PixelFormatR16Float:
        case MTL::PixelFormatDepth16Unorm:
            return 2;
        case MTL::PixelFormatR32Float:
            return 4;
        default:
            return 4;
    }
}

static bool is_depth_format(GRIPixelFormat fmt)
{
    return fmt == GRIPixelFormat::Depth32Float || fmt == GRIPixelFormat::Depth16Unorm;
}

MetalTexture2D::MetalTexture2D(MetalDevice* device, const GRITexture2DDesc& desc)
    : m_device(*device),
      m_width(desc.width),
      m_height(desc.height),
      m_mip_count(desc.num_mip_levels)
{
    MTL::PixelFormat mtl_format = to_metal_pixel_format(desc.format);

    MTL::TextureDescriptor* tex_desc =
        MTL::TextureDescriptor::texture2DDescriptor(mtl_format, desc.width, desc.height, desc.num_mip_levels > 1);

    if (desc.depth > 1)
    {
        tex_desc->setTextureType(MTL::TextureType3D);
        tex_desc->setDepth(desc.depth);
        MTL::TextureUsage usage = MTL::TextureUsageShaderRead;
        if (desc.allow_unordered_access)
        {
            usage |= MTL::TextureUsageShaderWrite;
        }
        tex_desc->setUsage(usage);
        m_texture = m_device.get_device()->newTexture(tex_desc);
        if (desc.initial_data)
        {
            const uint32_t row = desc.width * bytes_per_pixel(desc.format);
            m_texture->replaceRegion(MTL::Region::Make3D(0, 0, 0, desc.width, desc.height, desc.depth), 0, 0,
                                     desc.initial_data, row, row * desc.height);
        }
        return;
    }

    if (desc.sample_count > 1)
    {
        tex_desc->setTextureType(MTL::TextureType2DMultisample);
        tex_desc->setSampleCount(desc.sample_count);
        tex_desc->setStorageMode(MTL::StorageModePrivate);
    }

    if (is_depth_format(desc.format))
    {
        tex_desc->setStorageMode(MTL::StorageModePrivate);
        tex_desc->setUsage(MTL::TextureUsageRenderTarget | MTL::TextureUsageShaderRead);
    }
    else
    {
        MTL::TextureUsage usage = MTL::TextureUsageRenderTarget | MTL::TextureUsageShaderRead;
        if (desc.allow_unordered_access)
        {
            usage |= MTL::TextureUsageShaderWrite;
        }
        tex_desc->setUsage(usage);
    }

    tex_desc->setMipmapLevelCount(desc.num_mip_levels);

    m_texture = m_device.get_device()->newTexture(tex_desc);

    if (desc.initial_data)
    {
        const uint32_t bpr    = desc.width * bytes_per_pixel(desc.format);
        MTL::Region    region = MTL::Region::Make2D(0, 0, desc.width, desc.height);
        m_texture->replaceRegion(region, 0, desc.initial_data, bpr);
    }
}

MetalTexture2D::MetalTexture2D(MetalDevice* device, MTL::Texture* texture, bool retain)
    : m_device(*device),
      m_texture(texture)
{
    if (m_texture && retain)
    {
        m_texture->retain();
    }

    if (m_texture)
    {
        m_width     = m_texture->width();
        m_height    = m_texture->height();
        m_mip_count = m_texture->mipmapLevelCount();
    }
}

MetalTexture2D::~MetalTexture2D()
{
    if (m_texture)
    {
        m_texture->release();
        m_texture = nullptr;
    }
}

void MetalTexture2D::bind_storage(MTL::ComputeCommandEncoder* encoder, uint32_t slot, uint32_t mip_level,
                                  uint32_t array_slice) const
{
    const bool is_plain_2d = m_texture->textureType() == MTL::TextureType2D;
    const bool is_volume   = m_texture->textureType() == MTL::TextureType3D;
    IG_CORE_ASSERT(!is_volume || (mip_level == 0 && (array_slice == 0 || array_slice == k_all_array_slices)),
                   "A volume binds whole");
    if (is_volume || array_slice == k_all_array_slices || (is_plain_2d && mip_level == 0 && array_slice == 0))
    {
        encoder->setTexture(m_texture, slot);
        return;
    }
    // Create a transient 2D view targeting a specific mip + array slice (or cubemap face).
    // setTexture retains the view internally; release here is safe and required to avoid leaking.
    MTL::Texture* view = m_texture->newTextureView(m_texture->pixelFormat(), MTL::TextureType2D,
                                                   NS::Range::Make(mip_level, 1), NS::Range::Make(array_slice, 1));
    encoder->setTexture(view, slot);
    view->release();
}

GRITexture2DPtr MetalGRI::create_texture2d(const GRITexture2DDesc& desc)
{
    return create_shared<MetalTexture2D>(m_device, desc);
}

// Frames are committed to the graphics queue without waiting, and these helpers run on other command buffers.
static void wait_for_submitted_work(MetalDevice& device)
{
    MTL::CommandBuffer* fence = device.graphics_queue().get_queue()->commandBuffer();
    fence->commit();
    fence->waitUntilCompleted();
}

void MetalGRI::generate_mips(GRITexture2D* tex)
{
    MetalTexture2D* mtl = static_cast<MetalTexture2D*>(tex);
    if (mtl->get_mip_count() < 2)
    {
        return;
    }

    MTL_AUTORELEASE_POOL;
    wait_for_submitted_work(*m_device);
    MTL::CommandBuffer*      blit_cb = m_device->compute_queue().get_queue()->commandBuffer();
    MTL::BlitCommandEncoder* enc     = blit_cb->blitCommandEncoder();
    enc->generateMipmaps(mtl->get_texture());
    enc->endEncoding();
    blit_cb->commit();
    blit_cb->waitUntilCompleted();
}

GRISamplerStatePtr MetalGRI::create_sampler_state(const GRISamplerDesc& desc)
{
    MTL::SamplerDescriptor* sd = MTL::SamplerDescriptor::alloc()->init();

    MTL::SamplerMinMagFilter filter =
        desc.linear_filter ? MTL::SamplerMinMagFilterLinear : MTL::SamplerMinMagFilterNearest;
    sd->setMinFilter(filter);
    sd->setMagFilter(filter);
    sd->setMipFilter(desc.linear_filter ? MTL::SamplerMipFilterLinear : MTL::SamplerMipFilterNearest);

    MTL::SamplerAddressMode address =
        desc.clamp_to_edge ? MTL::SamplerAddressModeClampToEdge : MTL::SamplerAddressModeRepeat;
    sd->setSAddressMode(address);
    sd->setTAddressMode(address);
    sd->setRAddressMode(address);

    MTL::SamplerState* sampler = m_device->get_device()->newSamplerState(sd);
    sd->release();

    IG_CORE_ASSERT(sampler, "MetalGRI: failed to create sampler state");
    return create_shared<MetalSamplerState>(sampler);
}

void MetalGRI::read_texture_sync(GRITexture2D* tex, uint32_t face, uint32_t mip, Vector<uint8_t>& out)
{
    MetalTexture2D* mtl   = static_cast<MetalTexture2D*>(tex);
    uint32_t        w     = std::max(1u, mtl->get_width() >> mip);
    uint32_t        h     = std::max(1u, mtl->get_height() >> mip);
    uint32_t        bpp   = bytes_per_pixel_mtl(mtl->get_texture()->pixelFormat());
    uint32_t        pitch = w * bpp;
    size_t          total = static_cast<size_t>(pitch) * h;

    MTL::Buffer* staging = m_device->get_device()->newBuffer(total, MTL::ResourceStorageModeShared);
    IG_CORE_ASSERT(staging, "MetalGRI: failed to allocate readback staging buffer");

    wait_for_submitted_work(*m_device);
    MTL::CommandBuffer*      blit_cb = m_device->compute_queue().get_queue()->commandBuffer();
    MTL::BlitCommandEncoder* enc     = blit_cb->blitCommandEncoder();

    // A volume has no faces; the argument picks its depth slice.
    const bool volume = mtl->get_texture()->textureType() == MTL::TextureType3D;
    enc->copyFromTexture(mtl->get_texture(), volume ? 0 : face, mip, MTL::Origin{0, 0, volume ? face : 0},
                         MTL::Size{w, h, 1}, staging,
                         /*destinationOffset=*/0,
                         /*destinationBytesPerRow=*/pitch,
                         /*destinationBytesPerImage=*/0);

    enc->endEncoding();
    blit_cb->commit();
    // Wait for GPU completion before reading shared memory.
    blit_cb->waitUntilCompleted();

    out.resize(total);
    memcpy(out.data(), staging->contents(), total);

    staging->release();
    blit_cb->release();
}

void MetalGRI::update_texture(GRITexture2D* tex, uint32_t face, uint32_t mip, const void* data, size_t size)
{
    MetalTexture2D* mtl    = static_cast<MetalTexture2D*>(tex);
    const uint32_t  width  = std::max(1u, mtl->get_width() >> mip);
    const uint32_t  height = std::max(1u, mtl->get_height() >> mip);
    IG_CORE_ASSERT(size % height == 0, "MetalGRI::update_texture: data is not tightly packed rows");

    MTL::Buffer*             staging = m_device->get_device()->newBuffer(data, size, MTL::ResourceStorageModeShared);
    MTL::CommandBuffer*      blit_cb = m_device->graphics_queue().get_queue()->commandBuffer();
    MTL::BlitCommandEncoder* enc     = blit_cb->blitCommandEncoder();
    enc->copyFromBuffer(staging, 0, size / height, size, MTL::Size{width, height, 1}, mtl->get_texture(), face, mip,
                        MTL::Origin{0, 0, 0});
    enc->endEncoding();
    blit_cb->commit();
    blit_cb->waitUntilCompleted();
    staging->release();
}

GRITexture2DPtr MetalGRI::create_cubemap(const GRITexture2DDesc& desc)
{
    IG_CORE_ASSERT(desc.width == desc.height, "Cubemap faces must be square");
    IG_CORE_ASSERT(desc.width > 0, "Cubemap face size must be > 0");

    MTL::PixelFormat        mtl_format = to_metal_pixel_format(desc.format);
    MTL::TextureDescriptor* td         = MTL::TextureDescriptor::alloc()->init();

    // More than one layer is an array of cubes, whose slices count faces: cube * 6 + face.
    td->setTextureType(desc.array_layers > 1 ? MTL::TextureTypeCubeArray : MTL::TextureTypeCube);
    td->setPixelFormat(mtl_format);
    td->setWidth(desc.width);
    td->setHeight(desc.height);
    td->setMipmapLevelCount(desc.num_mip_levels);
    td->setArrayLength(desc.array_layers);
    MTL::TextureUsage cube_usage = MTL::TextureUsageShaderRead | MTL::TextureUsageRenderTarget;
    if (desc.allow_unordered_access)
    {
        cube_usage |= MTL::TextureUsageShaderWrite;
    }
    td->setUsage(cube_usage);
    td->setStorageMode(MTL::StorageModePrivate);

    MTL::Texture* texture = m_device->get_device()->newTexture(td);
    td->release();

    IG_CORE_ASSERT(texture, "MetalGRI: failed to allocate cubemap texture");

    if (desc.initial_data)
    {
        const uint32_t bytes_per_row  = desc.width * bytes_per_pixel(desc.format);
        const uint32_t bytes_per_face = bytes_per_row * desc.height;
        IG_CORE_ASSERT(desc.initial_data_size == bytes_per_face * 6, "Cubemap initial data must hold six faces");

        MTL::Buffer*             staging = m_device->get_device()->newBuffer(desc.initial_data, desc.initial_data_size,
                                                                             MTL::ResourceStorageModeShared);
        MTL::CommandBuffer*      blit_cb = m_device->graphics_queue().get_queue()->commandBuffer();
        MTL::BlitCommandEncoder* enc     = blit_cb->blitCommandEncoder();
        for (uint32_t face = 0; face < 6; ++face)
        {
            enc->copyFromBuffer(staging, face * bytes_per_face, bytes_per_row, bytes_per_face,
                                MTL::Size{desc.width, desc.height, 1}, texture, face, 0, MTL::Origin{0, 0, 0});
        }
        enc->endEncoding();
        blit_cb->commit();
        blit_cb->waitUntilCompleted();
        staging->release();
    }
    return create_shared<MetalTexture2D>(m_device, texture, false);
}
} // namespace Ignis
