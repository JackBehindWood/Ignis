#pragma once

namespace Ignis
{

class AssetKindRegistry;
struct SceneEditorContext;

// The context must outlive the registry.
void register_editor_asset_kinds(SceneEditorContext& context, AssetKindRegistry& kinds);

} // namespace Ignis
