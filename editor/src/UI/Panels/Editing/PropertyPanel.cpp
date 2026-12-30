#include "edpch.h"
#include "PropertyPanel.h"

#include "Assets/EditorResourceCache.h"
#include "Editing/ComponentList.h"
#include "Editing/EditorModules.h"
#include "Editing/SceneEditorContext.h"
#include <Ignis/Reflection/TypeRegistry.h>

namespace Ignis
{

PropertyPanel::PropertyPanel(SceneEditorContext& context)
    : m_context(context),
      m_inspector(context)
{
}

void PropertyPanel::draw()
{
    SceneEditorContext* data     = &m_context;
    Entity*             selected = &data->selected_entity;

    if (!selected->is_valid())
    {
        ImGui::TextDisabled("No entity selected");
        return;
    }

    m_inspector.draw(*data->scene, *selected, data->dispatcher, data->sim_state != SimulationState::Stopped);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    const float btn_w = ImGui::GetContentRegionAvail().x;
    if (ImGui::Button("Add Component", {btn_w, 0.0f}))
    {
        ImGui::OpenPopup("##AddComponent");
    }

    draw_add_component_popup(data, selected);
}

void PropertyPanel::draw_add_component_popup(SceneEditorContext* data, Entity* selected)
{
    ImGui::SetNextWindowSize({280.0f, 0.0f});
    if (ImGui::BeginPopup("##AddComponent"))
    {
        if (ImGui::IsWindowAppearing())
        {
            m_component_search[0] = '\0';
        }
        ImGui::TextDisabled("Search:");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::InputText("##CompSearch", m_component_search, sizeof(m_component_search));

        ImGui::Separator();
        ImGui::Spacing();

        auto draw_popup_item = [&](const Reflect::TypeInfo& type)
        {
            // It can still be added; it does nothing until its module is back on.
            const EditorModule* off = module_off_for(type);
            if (ImGui::MenuItem(component_title(type).c_str(), off ? "off" : nullptr))
            {
                add_component(*data->scene, *selected, type, EditorResourceCache::get().get_fallback_mesh_id(),
                              data->dispatcher);
                m_component_search[0] = '\0';
            }
        };

        bool attached_all = true;

        Vector<const Reflect::TypeInfo*>                       ungrouped;
        Vector<String>                                         category_order;
        UnorderedMap<String, Vector<const Reflect::TypeInfo*>> grouped;

        for (const Reflect::TypeInfo* type : Reflect::TypeRegistry::of_kind(Reflect::TypeKind::Component))
        {
            if (!is_listed(*type) || type->component->has(*selected))
            {
                continue;
            }
            attached_all = false;

            const String category = type->meta.category ? type->meta.category : "";
            if (!str_icontains(component_title(*type).c_str(), m_component_search) &&
                !(!category.empty() && str_icontains(category.c_str(), m_component_search)))
            {
                continue;
            }

            if (category.empty())
            {
                ungrouped.push_back(type);
            }
            else
            {
                if (grouped.find(category) == grouped.end())
                {
                    category_order.push_back(category);
                }
                grouped[category].push_back(type);
            }
        }

        if (attached_all)
        {
            ImGui::TextDisabled("All components attached");
        }
        else
        {
            for (const Reflect::TypeInfo* type : ungrouped)
            {
                draw_popup_item(*type);
            }
            if (!ungrouped.empty() && !category_order.empty())
            {
                ImGui::Separator();
            }

            for (const auto& cat : category_order)
            {
                if (ImGui::BeginMenu(cat.c_str()))
                {
                    for (const Reflect::TypeInfo* type : grouped[cat])
                    {
                        draw_popup_item(*type);
                    }
                    ImGui::EndMenu();
                }
            }
        }

        ImGui::EndPopup();
    }
}

} // namespace Ignis
