#pragma once

#include "Commands/CommandDispatcher.h"
#include "Editing/SceneEditorContext.h"
#include "UI/Panels/Editing/PropertyWidgets.h"
#include <Ignis/Reflection/TypeInfo.h>
#include <Ignis/Scene/Components/Components.h>

namespace Ignis::InspectorUI
{

// Returns true when an asset was dropped onto the thumbnail or the slot was cleared.
bool draw_asset(const char* label, AssetID& id, AssetType asset_type);
void draw_mesh_renderer(const PropertyView& view, const Reflect::TypeInfo& type, MeshRendererComponent& renderer);
void draw_material(const PropertyView& view, Entity entity, const Reflect::TypeInfo& type, MaterialComponent& material,
                   CommandDispatcher& dispatcher, SceneEditorContext& context);

} // namespace Ignis::InspectorUI
