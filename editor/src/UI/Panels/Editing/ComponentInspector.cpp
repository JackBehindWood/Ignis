#include "edpch.h"
#include "UI/Panels/Editing/ComponentInspector.h"
#include "UI/Panels/Editing/AssetSlot.h"
#include "UI/Panels/Editing/PropertyWidgets.h"
#include "UI/Panels/Editing/ScriptSection.h"
#include "UI/ImExt/ImExt.h"
#include "Commands/SceneCommands.h"
#include "Editing/AssetAssignment.h"
#include "Editing/ComponentList.h"
#include "Editing/ScriptAssignment.h"
#include "Assets/EditorResourceCache.h"
#include "Assets/EditorAssetManager.h"
#include "Project/ScriptManager.h"

#include <Ignis/Asset/AssetMesh.h>
#include <Ignis/Core/Shell.h>
#include <Ignis/Reflection/Engine.gen.h>
#include <Ignis/Reflection/Serialize.h>
#include <Ignis/Reflection/TypeRegistry.h>
#include <Ignis/Scene/EntityRef.h>

namespace Ignis
{

namespace
{

using Reflect::Property;

using Reflect::PropertyFlags;

using Reflect::PropertyMeta;

using Reflect::TypeInfo;

using Reflect::TypeKind;

using Reflect::ValueKind;

using Reflect::WidgetHint;

template <typename T>
bool is_type(const TypeInfo& type)
{
    return &type == &Reflect::TypeOf<T>::get();
}

void draw_sky(SkyComponent& sky)
{
    ImGui::Text("Environment: %s", sky.environment.empty() ? "Procedural" : sky.environment.c_str());
    if (!sky.environment.empty() && ImGui::SmallButton("Use Procedural"))
    {
        sky.environment.clear();
    }
    ImGui::TextDisabled("Bake an .hdr in IBL Studio to change it.");
}

struct Section
{
    Entity              entity;
    const TypeInfo&     type;
    void*               component;
    CommandDispatcher&  dispatcher;
    SceneEditorContext& context;
    bool                locked;
};

using SectionDrawer = void (*)(const Section&);

SectionDrawer section_drawer(const TypeInfo& type)
{
    static const UnorderedMap<const TypeInfo*, SectionDrawer> s_drawers = {
        {&Reflect::TypeOf<MeshRendererComponent>::get(), [](const Section& s)
         { InspectorUI::draw_mesh_renderer(s.type, *static_cast<MeshRendererComponent*>(s.component)); }},
        {&Reflect::TypeOf<MaterialComponent>::get(),
         [](const Section& s)
         {
             InspectorUI::draw_material(s.entity, s.type, *static_cast<MaterialComponent*>(s.component), s.dispatcher,
                                        s.context);
         }},
        {&Reflect::TypeOf<ScriptComponent>::get(),
         [](const Section& s) { InspectorUI::draw_script(*static_cast<ScriptComponent*>(s.component), s.locked); }},
        {&Reflect::TypeOf<SkyComponent>::get(),
         [](const Section& s) { draw_sky(*static_cast<SkyComponent*>(s.component)); }},
    };
    const auto it = s_drawers.find(&type);
    return it == s_drawers.end() ? nullptr : it->second;
}

} // namespace

void ComponentInspector::draw_name(Entity entity)
{
    if (!entity.has_component<NameComponent>())
    {
        return;
    }
    const TypeInfo&  type   = Reflect::TypeOf<NameComponent>::get();
    Optional<String> before = snapshot_component(entity, type);
    String&          name   = entity.get_component<NameComponent>().name;

    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), "%s", name.c_str());
    if (ImGui::InputText("Name", buffer, sizeof(buffer), ImGuiInputTextFlags_EnterReturnsTrue))
    {
        name = buffer;
        m_edits.track(entity, type, std::move(before));
    }
}

void ComponentInspector::draw_section(Entity entity, const TypeInfo& type, CommandDispatcher& dispatcher)
{
    ImGui::PushID(type.name);
    bool       keep     = true;
    const bool closable = !is_type<TransformComponent>(type);
    String     header   = component_title(type);
    if (is_type<ScriptComponent>(type))
    {
        const String& script = static_cast<ScriptComponent*>(type.component->get(entity))->script_class;
        // The part after ### keeps the header's open state while the class changes.
        header = (script.empty() ? header : script + " (Script)") + "###header";
    }
    const bool open =
        ImGui::CollapsingHeader(header.c_str(), closable ? &keep : nullptr, ImGuiTreeNodeFlags_DefaultOpen);
    Optional<String> before = snapshot_component(entity, type);

    if (!keep)
    {
        type.component->remove(entity);
    }
    else if (open)
    {
        void* component = type.component->get(entity);
        ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.65f);
        if (const SectionDrawer drawer = section_drawer(type))
        {
            drawer({entity, type, component, dispatcher, m_context, m_locked});
        }
        else
        {
            InspectorUI::draw_properties(type, component);
        }
        ImGui::PopItemWidth();
    }

    m_edits.track(entity, type, std::move(before));
    ImGui::PopID();
}

void ComponentInspector::draw(Scene& scene, Entity entity, CommandDispatcher& dispatcher, bool playing)
{
    m_locked = playing;
    ImGui::PushID(static_cast<int>(static_cast<uint32_t>(entity)));
    draw_name(entity);
    ImGui::Separator();

    const TypeInfo& transform = Reflect::TypeOf<TransformComponent>::get();
    if (transform.component->has(entity))
    {
        draw_section(entity, transform, dispatcher);
    }
    for (const TypeInfo* type : Reflect::TypeRegistry::of_kind(TypeKind::Component))
    {
        if (type != &transform && is_listed(*type) && type->component->has(entity))
        {
            draw_section(entity, *type, dispatcher);
        }
    }
    ImGui::PopID();

    // A drag changes the value every frame but is one step of history, recorded when it ends.
    if (!ImGui::IsAnyItemActive())
    {
        m_edits.flush(scene, dispatcher);
    }
}

} // namespace Ignis
