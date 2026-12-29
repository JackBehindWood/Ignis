#pragma once

#include "AssetHandler.h"

namespace Ignis
{

class ColourLutHandler : public AssetHandler
{
public:
    AssetType        get_type() const override;
    uint8_t          get_version() const override;
    bool             compile(const AssetMetadata& metadata) override;
    SharedPtr<Asset> load(const AssetMetadata& metadata) override;
    SharedPtr<Asset> create_default_fallback() const override;
    SharedPtr<Asset> load_from_bytes(const AssetMetadata& metadata, const Vector<uint8_t>& bytes) override;
};

} // namespace Ignis
