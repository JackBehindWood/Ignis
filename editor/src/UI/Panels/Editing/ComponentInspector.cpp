#include "edpch.h"
#include "UI/Panels/Editing/ComponentInspector.h"
#include "UI/Panels/Editing/AssetSlot.h"
#include "UI/Panels/Editing/PropertyWidgets.h"
#include "UI/Panels/Editing/ScriptSection.h"
#include "UI/ImExt/ImExt.h"
#include "UI/ImExt/Widgets.h"
#include "UI/Panels/Editing/PostSections.h"
#include "Commands/SceneCommands.h"
#include "Editing/EditorModules.h"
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
#include <Ignis/Scene/AtmosphereSun.h>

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

struct Section
{
    Entity                           entity;
    const TypeInfo&                  type;
    void*                            component;
    CommandDispatcher&               dispatcher;
    ComponentEdits&                  edits;
    SceneEditorContext&              context;
    bool                             locked;
    const InspectorUI::PropertyView& view;
};

using SectionDrawer = void (*)(const Section&);

// The light that stands in for a photographed sun, and the button that gives it the photo's brightness.
void draw_photo_sun(const Section& s, const SkyComponent& sky)
{
    const EnvironmentMaps maps =
        Renderer::get_global_cache().get_scene_environment(environment_name(sky.environment, true));
    if (!maps.sun)
    {
        ImGui::TextDisabled("No sun found in this picture.");
        return;
    }
    const entt::entity sun = find_atmosphere_sun(*s.context.scene);
    if (sun == entt::null)
    {
        ImGui::TextDisabled("No sun: add a Directional Light.");
        return;
    }
    Entity light{sun, s.context.scene};
    ImGui::Text("Sun: %s", light.get_component<NameComponent>().name.c_str());
    if (ImGui::SmallButton("Use the photo's sun brightness"))
    {
        const Math::Vec3f lux       = maps.sun->irradiance * sky.intensity;
        const float       brightest = Math::max(lux.x, Math::max(lux.y, lux.z));
        if (brightest > 0.0f)
        {
            const TypeInfo&  type      = Reflect::TypeOf<DirectionalLightComponent>::get();
            Optional<String> before    = snapshot_component(light, type);
            auto&            component = light.get_component<DirectionalLightComponent>();
            component.color            = lux * (1.0f / brightest);
            component.intensity        = brightest;
            s.edits.track(light, type, std::move(before));
        }
    }
}

// A heading and the rows named under it; a search leaves only the rows.
void property_group(const Section& s, const char* heading, InspectorUI::PropertyPredicate shown)
{
    if (s.view.filter.query.empty())
    {
        ImGui::SeparatorText(heading);
    }
    if (InspectorUI::begin_property_table())
    {
        InspectorUI::draw_property_rows(s.view, s.type, s.component, shown);
        InspectorUI::end_property_table();
    }
}

template <size_t N>
bool named(const Reflect::Property& property, const std::string_view (&names)[N])
{
    return std::ranges::find(names, std::string_view(property.name)) != std::end(names);
}

#define IG_ONLY(...)                                                                                                   \
    [](const Reflect::Property& property, const void*)                                                                 \
    {                                                                                                                  \
        constexpr std::string_view names[] = {__VA_ARGS__};                                                            \
        return named(property, names);                                                                                 \
    }

void draw_fog(const Section& s)
{
    property_group(s, "Medium", IG_ONLY("density", "height_falloff", "albedo", "anisotropy", "ambient_scale"));
    property_group(s, "Range", IG_ONLY("start_distance", "volumetric_distance"));
}

void draw_sky(const Section& s)
{
    auto&      sky  = *static_cast<SkyComponent*>(s.component);
    const bool hdri = sky.type == SkyType::HDRI;
    // The path is picked in IBL Studio.
    if (hdri)
    {
        property_group(s, "Sky", IG_ONLY("type", "intensity", "tint"));
        property_group(s, "Sun", IG_ONLY("sun_from_sky"));
    }
    else
    {
        property_group(s, "Sky", IG_ONLY("type", "tint"));
        property_group(s, "Atmosphere",
                       IG_ONLY("ground_albedo", "rayleigh_scale", "mie_scale", "mie_anisotropy", "ozone_scale"));
        property_group(s, "Sun", IG_ONLY("sun_disc_angle"));
        property_group(s, "Air", IG_ONLY("aerial_perspective_scale"));
    }
    if (sky.type != SkyType::HDRI)
    {
        const Scene&       scene = *s.context.scene;
        const entt::entity sun   = find_atmosphere_sun(scene);
        if (sun == entt::null)
        {
            ImGui::TextDisabled("No sun: add a Directional Light.");
        }
        else
        {
            ImGui::Text("Sun: %s", scene.registry().get<NameComponent>(sun).name.c_str());
        }
        return;
    }
    ImGui::Text("Environment: %s", sky.environment.empty() ? "None" : sky.environment.c_str());
    if (!sky.environment.empty() && ImGui::SmallButton("Clear"))
    {
        sky.environment.clear();
    }
    ImGui::TextDisabled("Bake an .hdr in IBL Studio to change it.");
    if (sky.sun_from_sky)
    {
        draw_photo_sun(s, sky);
    }
}

void draw_probe_bake(SceneEditorContext& context, Entity entity)
{
    const SharedPtr<const ProbeCubes>& baked = context.scene->probe_cubes();
    const uint64_t                     id    = static_cast<uint64_t>(entity.get_component<IDComponent>().id);
    if (!baked || !baked->index.contains(id))
    {
        ImGui::TextDisabled("Not baked: it reflects nothing yet.");
    }
    else if (baked->captures[baked->index.at(id)].scene_hash != context.probe_scene_hash)
    {
        ImGui::TextDisabled("Out of date: the scene changed since this bake.");
    }
    if (ImGui::Button("Bake all probes"))
    {
        context.bake_probes_requested = true;
    }
    ImGui::TextDisabled("Moving the probe bakes it again by itself.");
}

void draw_volume_bake(SceneEditorContext& context)
{
    const SharedPtr<const ProbeVolumes>& baked = context.scene->probe_volumes();
    if (!baked)
    {
        ImGui::TextDisabled("Not baked: it lights nothing yet.");
    }
    else if (baked->scene_hash != context.probe_scene_hash)
    {
        ImGui::TextDisabled("Out of date: the scene changed since this bake.");
    }
    else
    {
        ImGui::TextDisabled("%u probes baked.", baked->probes);
    }
    if (ImGui::Button("Bake volumes"))
    {
        context.bake_volumes_requested = true;
    }
}

SectionDrawer section_drawer(const TypeInfo& type)
{
    static const UnorderedMap<const TypeInfo*, SectionDrawer> s_drawers = {
        {&Reflect::TypeOf<MeshRendererComponent>::get(), [](const Section& s)
         { InspectorUI::draw_mesh_renderer(s.view, s.type, *static_cast<MeshRendererComponent*>(s.component)); }},
        {&Reflect::TypeOf<MaterialComponent>::get(),
         [](const Section& s)
         {
             InspectorUI::draw_material(s.view, s.entity, s.type, *static_cast<MaterialComponent*>(s.component),
                                        s.dispatcher, s.context);
         }},
        {&Reflect::TypeOf<ScriptComponent>::get(), [](const Section& s)
         { InspectorUI::draw_script(s.view.filter, *static_cast<ScriptComponent*>(s.component), s.locked); }},
        {&Reflect::TypeOf<SkyComponent>::get(), draw_sky},
        {&Reflect::TypeOf<FogComponent>::get(), draw_fog},
        {&Reflect::TypeOf<AmbientOcclusionComponent>::get(),
         [](const Section& s)
         {
             const bool bounce = !s.context.scene->registry().view<ScreenSpaceGIComponent>().empty();
             InspectorUI::draw_occlusion(s.view, s.type, *static_cast<AmbientOcclusionComponent*>(s.component), bounce);
         }},
        {&Reflect::TypeOf<ScreenSpaceReflectionsComponent>::get(),
         [](const Section& s)
         {
             InspectorUI::draw_reflections(s.view, s.type, *static_cast<ScreenSpaceReflectionsComponent*>(s.component));
         }},
        {&Reflect::TypeOf<ExposureComponent>::get(),
         [](const Section& s)
         {
             InspectorUI::draw_exposure(s.view, s.type, *static_cast<ExposureComponent*>(s.component),
                                        s.context.viewport.view.exposure_stats());
         }},
        {&Reflect::TypeOf<ColourGradingComponent>::get(), [](const Section& s)
         { InspectorUI::draw_grading(s.view, s.type, *static_cast<ColourGradingComponent*>(s.component)); }},
    };
    const auto it = s_drawers.find(&type);
    return it == s_drawers.end() ? nullptr : it->second;
}

Optional<ImExt::Icon> post_icon(const TypeInfo& type)
{
    if (is_type<ExposureComponent>(type))
    {
        return ImExt::Icon::Exposure;
    }
    if (is_type<BloomComponent>(type))
    {
        return ImExt::Icon::Bloom;
    }
    if (is_type<TonemapComponent>(type))
    {
        return ImExt::Icon::Tonemap;
    }
    if (is_type<ColourGradingComponent>(type))
    {
        return ImExt::Icon::Grading;
    }
    if (is_type<VignetteComponent>(type))
    {
        return ImExt::Icon::Vignette;
    }
    if (is_type<ShadowSettingsComponent>(type))
    {
        return ImExt::Icon::Shadow;
    }
    if (is_type<AmbientOcclusionComponent>(type))
    {
        return ImExt::Icon::Occlusion;
    }
    if (is_type<ScreenSpaceGIComponent>(type))
    {
        return ImExt::Icon::Bounce;
    }
    if (is_type<ScreenSpaceReflectionsComponent>(type))
    {
        return ImExt::Icon::Reflection;
    }
    if (is_type<SkyComponent>(type))
    {
        return ImExt::Icon::Sky;
    }
    if (is_type<FogComponent>(type))
    {
        return ImExt::Icon::Fog;
    }
    return NullOpt;
}

// A coloured square with the type's asset icon, or its initial when it has none.
void draw_component_icon(ImDrawList* draw, const TypeInfo& type, const String& title, ImVec2 min, float size)
{
    const ImVec2 max = {min.x + size, min.y + size};
    if (const Optional<ImExt::Icon> drawn = post_icon(type))
    {
        ImExt::DrawIcon(draw, *drawn, {min.x + size * 0.5f, min.y + size * 0.5f}, size * 0.55f,
                        ImGui::GetColorU32(ImGuiCol_Text));
        return;
    }
    const AssetKind kind    = is_type<MeshRendererComponent>(type) ? AssetKind::Mesh
                              : is_type<MaterialComponent>(type)   ? AssetKind::Material
                                                                   : AssetKind::Script;
    const bool      has_art = kind != AssetKind::Script || is_type<ScriptComponent>(type);
    if (GRITexture2D* icon = has_art ? EditorResourceCache::get().get_type_icon(kind) : nullptr)
    {
        draw->AddImage(reinterpret_cast<ImTextureID>(icon->get_native_handle()), min, max);
        return;
    }
    const float hue = static_cast<float>(std::hash<String>{}(type.name) % 360) / 360.0f;
    draw->AddRectFilled(min, max, ImColor::HSV(hue, 0.45f, 0.65f), 3.0f);
    const char   initial[2] = {title.empty() ? '?' : title.front(), '\0'};
    const ImVec2 text       = ImGui::CalcTextSize(initial);
    draw->AddText({min.x + (size - text.x) * 0.5f, min.y + (size - text.y) * 0.5f}, IM_COL32_WHITE, initial);
}

} // namespace

void ComponentInspector::draw_search()
{
    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), "%s", m_filter.query.c_str());
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##property_search", "Search properties", buffer, sizeof(buffer)))
    {
        m_filter.query = buffer;
    }
}

const String& ComponentInspector::defaults_of(const TypeInfo& type)
{
    String& defaults = m_defaults[&type];
    if (defaults.empty())
    {
        defaults = default_values(type, EditorResourceCache::get().get_fallback_mesh_id());
    }
    return defaults;
}

void ComponentInspector::draw_menu(const TypeInfo& type)
{
    if (!ImGui::BeginPopup("##component_menu"))
    {
        return;
    }
    // What a script is cannot change under a running scene.
    const bool frozen = m_locked && is_type<ScriptComponent>(type);
    const auto item   = [&](const char* label, Action action, bool enabled)
    {
        if (ImGui::MenuItem(label, nullptr, false, enabled))
        {
            m_request = Request{&type, action};
        }
    };
    item("Reset", Action::Reset, !frozen);
    item("Copy values", Action::Copy, true);
    item("Paste values", Action::Paste, !frozen && m_clipboard.can_paste(type));
    ImGui::Separator();
    item("Remove component", Action::Remove, !is_type<TransformComponent>(type));
    ImGui::EndPopup();
}

void ComponentInspector::apply(Scene& scene, Entity entity, const Request& request, CommandDispatcher& dispatcher)
{
    switch (request.action)
    {
        case Action::Reset:
            reset_component(scene, entity, *request.type, EditorResourceCache::get().get_fallback_mesh_id(),
                            dispatcher);
            break;
        case Action::Copy:
            m_clipboard.copy(entity, *request.type);
            break;
        case Action::Paste:
            m_clipboard.paste(scene, entity, *request.type, dispatcher);
            break;
        case Action::Remove:
            remove_component(scene, entity, *request.type, dispatcher);
            break;
    }
}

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
    const String title     = component_title(type);
    bool         searching = !m_filter.query.empty();
    if (searching && !m_filter.shows_any(title, type))
    {
        const TypeInfo* script = nullptr;
        if (is_type<ScriptComponent>(type))
        {
            const String& name = static_cast<ScriptComponent*>(type.component->get(entity))->script_class;
            script             = Reflect::TypeRegistry::find(name, TypeKind::Script);
        }
        if (!script || !m_filter.shows_any("Script", *script))
        {
            return;
        }
    }

    ImGui::PushID(type.name);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255, 255, 255, 10));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
    const bool visible =
        ImGui::BeginChild("##card", {0.0f, 0.0f}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    if (visible)
    {
        // A search opens every match without touching the header's remembered state.
        if (searching)
        {
            ImGui::SetNextItemOpen(true);
        }
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const bool   open  = ImGui::CollapsingHeader(searching ? "###found" : "###header",
                                                     ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
        {
            ImGui::OpenPopup("##component_menu");
        }

        String heading = title;
        if (is_type<ScriptComponent>(type))
        {
            const String& script = static_cast<ScriptComponent*>(type.component->get(entity))->script_class;
            heading              = script.empty() ? title : script + " (Script)";
        }
        const float  size = ImGui::GetFontSize();
        const float  pad  = ImGui::GetStyle().FramePadding.y;
        const ImVec2 icon = {start.x + ImGui::GetTreeNodeToLabelSpacing(), start.y + pad};
        ImDrawList*  draw = ImGui::GetWindowDrawList();
        draw_component_icon(draw, type, title, icon, size);
        draw->AddText({icon.x + size + ImGui::GetStyle().ItemInnerSpacing.x, icon.y}, ImGui::GetColorU32(ImGuiCol_Text),
                      heading.c_str());

        ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
        if (ImExt::IconButton("##more", ImExt::Icon::More, "Component actions"))
        {
            ImGui::OpenPopup("##component_menu");
        }
        draw_menu(type);

        Optional<String> before = snapshot_component(entity, type);
        if (open)
        {
            if (const EditorModule* off = module_off_for(type))
            {
                ImGui::TextDisabled("%s is off (View > Modules)", off->label);
            }
            void*                           component = type.component->get(entity);
            const InspectorUI::PropertyView view{m_filter, title, defaults_of(type)};
            ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.65f);
            if (const SectionDrawer drawer = section_drawer(type))
            {
                drawer({entity, type, component, dispatcher, m_edits, m_context, m_locked, view});
            }
            else if (InspectorUI::begin_property_table())
            {
                InspectorUI::draw_property_rows(view, type, component);
                InspectorUI::end_property_table();
            }
            ImGui::PopItemWidth();
            if (is_type<ReflectionProbeComponent>(type))
            {
                draw_probe_bake(m_context, entity);
            }
            if (is_type<IrradianceVolumeComponent>(type))
            {
                draw_volume_bake(m_context);
            }
        }
        m_edits.track(entity, type, std::move(before));
    }

    ImGui::EndChild();
    ImGui::PopID();
}

void ComponentInspector::draw(Scene& scene, Entity entity, CommandDispatcher& dispatcher, bool playing)
{
    m_locked = playing;
    ImGui::PushID(static_cast<int>(static_cast<uint32_t>(entity)));
    draw_name(entity);
    draw_search();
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
    if (!ImGui::IsAnyItemActive() && !ImExt::SliderAwaitingDoubleClick())
    {
        m_edits.flush(scene, dispatcher);
    }
    if (m_request)
    {
        apply(scene, entity, *m_request, dispatcher);
        m_request.reset();
    }
}

} // namespace Ignis
