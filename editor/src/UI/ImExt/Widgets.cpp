#include "edpch.h"
#include "UI/ImExt/Widgets.h"

namespace ImExt
{

namespace
{

void draw_icon(ImDrawList* draw, Icon icon, ImVec2 centre, float r, ImU32 colour)
{
    const float x     = centre.x;
    const float y     = centre.y;
    const float width = 1.5f;
    switch (icon)
    {
        case Icon::Back:
        case Icon::Forward:
        {
            const float side = icon == Icon::Back ? -1.0f : 1.0f;
            draw->AddLine({x - side * r * 0.3f, y - r * 0.6f}, {x + side * r * 0.35f, y}, colour, width);
            draw->AddLine({x + side * r * 0.35f, y}, {x - side * r * 0.3f, y + r * 0.6f}, colour, width);
            break;
        }
        case Icon::Reload:
        {
            const float radius = r * 0.65f;
            draw->PathArcTo(centre, radius, 0.3f, 5.3f, 20);
            draw->PathStroke(colour, 0, width);
            const ImVec2 tip{x + radius * cosf(5.3f), y + radius * sinf(5.3f)};
            draw->AddTriangleFilled({tip.x - 2.0f, tip.y - 3.5f}, {tip.x + 4.0f, tip.y}, {tip.x - 2.5f, tip.y + 2.5f},
                                    colour);
            break;
        }
        case Icon::NewFolder:
            draw->AddRect({x - r * 0.8f, y - r * 0.35f}, {x + r * 0.8f, y + r * 0.6f}, colour, 2.0f, 0, width);
            draw->AddLine({x - r * 0.8f, y - r * 0.6f}, {x - r * 0.1f, y - r * 0.6f}, colour, width);
            draw->AddLine({x - r * 0.3f, y + r * 0.12f}, {x + r * 0.3f, y + r * 0.12f}, colour, width);
            draw->AddLine({x, y - r * 0.18f}, {x, y + r * 0.42f}, colour, width);
            break;
        case Icon::Grid:
            for (const float dx : {-0.65f, 0.1f})
            {
                for (const float dy : {-0.65f, 0.1f})
                {
                    draw->AddRectFilled({x + dx * r, y + dy * r}, {x + (dx + 0.55f) * r, y + (dy + 0.55f) * r}, colour,
                                        1.0f);
                }
            }
            break;
        case Icon::List:
            for (const float dy : {-0.5f, 0.0f, 0.5f})
            {
                draw->AddLine({x - r * 0.65f, y + dy * r}, {x + r * 0.65f, y + dy * r}, colour, width);
            }
            break;
        case Icon::More:
            for (const float dx : {-0.5f, 0.0f, 0.5f})
            {
                draw->AddCircleFilled({x + dx * r, y}, 1.4f, colour);
            }
            break;
    }
}

ImU32 frame_colour(bool active)
{
    return ImGui::GetColorU32(ImGui::IsItemActive()    ? ImGuiCol_ButtonActive
                              : ImGui::IsItemHovered() ? ImGuiCol_ButtonHovered
                              : active                 ? ImGuiCol_Header
                                                       : ImGuiCol_FrameBg);
}

double s_slider_click_time  = -1.0;
float  s_value_before_click = 0.0f;

// The first click of a double-click has already moved the value, so it is put back before typing.
bool type_on_double_click(float* value, float before, bool changed)
{
    if (ImGui::IsItemActivated())
    {
        s_slider_click_time = ImGui::GetTime();
        if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) == 1)
        {
            s_value_before_click = before;
        }
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
    {
        *value              = s_value_before_click;
        s_slider_click_time = -1.0;
        ImGui::SetKeyboardFocusHere(-1);
        return true;
    }
    return changed;
}

} // namespace

bool SliderFloat(const char* label, float* value, float min, float max, const char* format)
{
    const float before  = *value;
    const bool  changed = ImGui::SliderFloat(label, value, min, max, format);
    return type_on_double_click(value, before, changed);
}

bool SliderAngle(const char* label, float* radians)
{
    const float before  = *radians;
    const bool  changed = ImGui::SliderAngle(label, radians);
    return type_on_double_click(radians, before, changed);
}

bool SliderAwaitingDoubleClick()
{
    return s_slider_click_time >= 0.0 && ImGui::GetTime() - s_slider_click_time < ImGui::GetIO().MouseDoubleClickTime;
}

bool IconButton(const char* id, Icon icon, const char* tooltip, bool active)
{
    const float  size    = ImGui::GetFrameHeight();
    const bool   clicked = ImGui::InvisibleButton(id, {size, size});
    const ImVec2 min     = ImGui::GetItemRectMin();
    const ImVec2 max     = ImGui::GetItemRectMax();
    ImDrawList*  draw    = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, frame_colour(active), 4.0f);
    draw_icon(draw, icon, {(min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f}, size * 0.4f,
              ImGui::GetColorU32(ImGuiCol_Text));
    if (tooltip && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
    {
        ImGui::SetTooltip("%s", tooltip);
    }
    return clicked;
}

bool ResetButton(const char* id, const char* tooltip)
{
    const float  size    = ImGui::GetFrameHeight();
    const bool   clicked = ImGui::InvisibleButton(id, {size, size});
    const bool   hovered = ImGui::IsItemHovered();
    const ImVec2 min     = ImGui::GetItemRectMin();
    const float  x       = min.x + size * 0.5f;
    const float  y       = min.y + size * 0.5f;
    const float  r       = size * 0.27f;
    ImDrawList*  draw    = ImGui::GetWindowDrawList();
    if (hovered)
    {
        draw->AddCircleFilled(
            {x, y}, size * 0.48f,
            ImGui::GetColorU32(ImGui::IsItemActive() ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered));
    }

    // A straight run from the head on the left, turning back underneath.
    const ImU32 colour = hovered ? ImGui::GetColorU32(ImGuiCol_Text) : IM_COL32(225, 170, 80, 255);
    const float top    = y - r * 0.45f;
    const float bend   = r * 0.6f;
    draw->PathLineTo({x - r * 0.35f, top});
    draw->PathLineTo({x + r * 0.35f, top});
    draw->PathArcTo({x + r * 0.35f, top + bend}, bend, -IM_PI * 0.5f, IM_PI * 0.5f, 10);
    draw->PathLineTo({x - r * 0.45f, top + 2.0f * bend});
    draw->PathStroke(colour, 0, 1.5f);
    draw->AddTriangleFilled({x - r, top}, {x - r * 0.3f, top - r * 0.5f}, {x - r * 0.3f, top + r * 0.5f}, colour);

    if (tooltip && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
    {
        ImGui::SetTooltip("%s", tooltip);
    }
    return clicked;
}

bool Pill(const char* label, bool active, ImU32 accent)
{
    const ImVec2 text    = ImGui::CalcTextSize(label, nullptr, true);
    const float  height  = ImGui::GetFrameHeight();
    const float  marker  = accent ? 12.0f : 0.0f;
    const bool   clicked = ImGui::InvisibleButton(label, {text.x + marker + 16.0f, height});
    const ImVec2 min     = ImGui::GetItemRectMin();
    const ImVec2 max     = ImGui::GetItemRectMax();
    ImDrawList*  draw    = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, frame_colour(active), height * 0.5f);
    if (accent)
    {
        draw->AddCircleFilled({min.x + 11.0f, (min.y + max.y) * 0.5f}, 3.5f, accent);
    }
    draw->AddText({min.x + 8.0f + marker, min.y + (height - text.y) * 0.5f},
                  ImGui::GetColorU32(active || !accent ? ImGuiCol_Text : ImGuiCol_TextDisabled), label,
                  ImGui::FindRenderedTextEnd(label));
    return clicked;
}

bool DialogButton(const char* label, ButtonKind kind)
{
    const bool coloured = kind != ButtonKind::Secondary;
    if (coloured)
    {
        const bool danger = kind == ButtonKind::Danger;
        ImGui::PushStyleColor(ImGuiCol_Button, danger ? IM_COL32(150, 50, 50, 255) : IM_COL32(55, 95, 150, 255));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                              danger ? IM_COL32(185, 62, 62, 255) : IM_COL32(70, 118, 185, 255));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, danger ? IM_COL32(120, 40, 40, 255) : IM_COL32(45, 78, 125, 255));
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    const bool clicked = ImGui::Button(label, {120.0f, 0.0f});
    ImGui::PopStyleVar();
    if (coloured)
    {
        ImGui::PopStyleColor(3);
    }
    return clicked;
}

void EmptyState(const char* title, const char* hint)
{
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const auto   line  = [&](const char* text)
    {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max((avail.x - ImGui::CalcTextSize(text).x) * 0.5f, 0.0f));
        ImGui::TextDisabled("%s", text);
    };
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::max(avail.y * 0.35f, 0.0f));
    line(title);
    if (hint)
    {
        line(hint);
    }
}

void RowStripe(int row, float height)
{
    if (row % 2 == 0)
    {
        return;
    }
    const ImVec2 min = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(min, {min.x + ImGui::GetContentRegionAvail().x, min.y + height},
                                              IM_COL32(255, 255, 255, 8));
}

} // namespace ImExt
