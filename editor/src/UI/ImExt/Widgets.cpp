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
        case Icon::Exposure:
            draw->AddCircleFilled(centre, r * 0.3f, colour);
            for (int i = 0; i < 8; ++i)
            {
                const float a = static_cast<float>(i) * IM_PI * 0.25f;
                draw->AddLine({x + cosf(a) * r * 0.55f, y + sinf(a) * r * 0.55f},
                              {x + cosf(a) * r * 0.85f, y + sinf(a) * r * 0.85f}, colour, width);
            }
            break;
        case Icon::Bloom:
            draw->AddCircleFilled(centre, r * 0.28f, colour);
            draw->AddCircle(centre, r * 0.58f, (colour & 0x00ffffff) | 0x90000000, 0, width);
            draw->AddCircle(centre, r * 0.88f, (colour & 0x00ffffff) | 0x48000000, 0, width);
            break;
        case Icon::Tonemap:
            draw->AddBezierCubic({x - r * 0.75f, y + r * 0.65f}, {x, y + r * 0.6f}, {x - r * 0.1f, y - r * 0.65f},
                                 {x + r * 0.75f, y - r * 0.65f}, colour, width);
            break;
        case Icon::Grading:
            draw->AddCircleFilled({x, y - r * 0.4f}, r * 0.34f, IM_COL32(225, 90, 90, 255));
            draw->AddCircleFilled({x - r * 0.42f, y + r * 0.32f}, r * 0.34f, IM_COL32(100, 190, 100, 255));
            draw->AddCircleFilled({x + r * 0.42f, y + r * 0.32f}, r * 0.34f, IM_COL32(90, 140, 230, 255));
            break;
        case Icon::Sky:
            draw->AddCircleFilled({x + r * 0.25f, y - r * 0.2f}, r * 0.35f, IM_COL32(235, 190, 80, 255));
            draw->AddLine({x - r * 0.8f, y + r * 0.45f}, {x + r * 0.8f, y + r * 0.45f}, colour, width);
            break;
        case Icon::Fog:
            draw->AddLine({x - r * 0.6f, y - r * 0.45f}, {x + r * 0.5f, y - r * 0.45f}, colour, width);
            draw->AddLine({x - r * 0.8f, y}, {x + r * 0.8f, y}, colour, width);
            draw->AddLine({x - r * 0.45f, y + r * 0.45f}, {x + r * 0.65f, y + r * 0.45f}, colour, width);
            break;
        case Icon::Shading:
            draw->AddCircle(centre, r * 0.75f, colour, 0, width);
            draw->PathArcTo(centre, r * 0.75f, -1.5708f, 1.5708f, 16);
            draw->PathFillConvex(colour);
            break;
        case Icon::Edges:
            for (int step = 0; step < 3; ++step)
            {
                const float left = x - r * 0.75f + r * 0.5f * step;
                const float top  = y + r * 0.25f - r * 0.5f * step;
                draw->AddRectFilled({left, top}, {left + r * 0.45f, y + r * 0.75f}, colour);
            }
            break;
        case Icon::Gauge:
            draw->PathArcTo({x, y + r * 0.3f}, r * 0.8f, 3.1416f, 6.2832f, 20);
            draw->PathStroke(colour, 0, width);
            draw->AddLine({x, y + r * 0.3f}, {x + r * 0.45f, y - r * 0.25f}, colour, width);
            break;
        case Icon::Modules:
            for (const float dx : {-0.75f, 0.1f})
            {
                for (const float dy : {-0.75f, 0.1f})
                {
                    draw->AddRect({x + dx * r, y + dy * r}, {x + (dx + 0.65f) * r, y + (dy + 0.65f) * r}, colour, 1.0f,
                                  0, width);
                }
            }
            break;
        case Icon::Magnifier:
            draw->AddCircle({x - r * 0.15f, y - r * 0.15f}, r * 0.55f, colour, 0, width);
            draw->AddLine({x + r * 0.25f, y + r * 0.25f}, {x + r * 0.75f, y + r * 0.75f}, colour, width * 1.5f);
            break;
        case Icon::Sliders:
            for (int row = 0; row < 3; ++row)
            {
                const float at = y + r * 0.55f * (row - 1);
                draw->AddLine({x - r * 0.8f, at}, {x + r * 0.8f, at}, colour, width);
                draw->AddCircleFilled({x + r * (row == 1 ? 0.35f : -0.3f), at}, r * 0.2f, colour);
            }
            break;
        case Icon::Vignette:
            draw->AddRect({x - r * 0.8f, y - r * 0.65f}, {x + r * 0.8f, y + r * 0.65f}, colour, 2.0f, 0, width);
            draw->AddEllipse(centre, {r * 0.5f, r * 0.38f}, colour, 0.0f, 0, width);
            break;
        case Icon::Shadow:
            draw->AddCircleFilled({x - r * 0.2f, y - r * 0.2f}, r * 0.5f, colour);
            draw->AddEllipseFilled({x + r * 0.25f, y + r * 0.55f}, {r * 0.55f, r * 0.2f},
                                   (colour & 0x00ffffff) | 0x80000000);
            break;
        case Icon::Occlusion:
            draw->AddLine({x - r * 0.7f, y - r * 0.7f}, {x - r * 0.7f, y + r * 0.7f}, colour, width);
            draw->AddLine({x - r * 0.7f, y + r * 0.7f}, {x + r * 0.7f, y + r * 0.7f}, colour, width);
            draw->AddTriangleFilled({x - r * 0.7f, y - r * 0.1f}, {x - r * 0.7f, y + r * 0.7f},
                                    {x + r * 0.1f, y + r * 0.7f}, colour);
            break;
        case Icon::Bounce:
        {
            draw->AddLine({x - r * 0.8f, y + r * 0.7f}, {x + r * 0.8f, y + r * 0.7f}, colour, width);
            draw->AddCircleFilled({x - r * 0.55f, y - r * 0.5f}, r * 0.25f, colour);
            draw->AddLine({x - r * 0.45f, y - r * 0.3f}, {x, y + r * 0.6f}, colour, width);
            draw->AddLine({x, y + r * 0.6f}, {x + r * 0.55f, y - r * 0.4f}, colour, width);
            draw->AddTriangleFilled({x + r * 0.75f, y - r * 0.75f}, {x + r * 0.25f, y - r * 0.4f},
                                    {x + r * 0.75f, y - r * 0.2f}, colour);
            break;
        }
        case Icon::Reflection:
            draw->AddTriangleFilled({x, y - r * 0.8f}, {x - r * 0.55f, y - r * 0.1f}, {x + r * 0.55f, y - r * 0.1f},
                                    colour);
            draw->AddLine({x - r * 0.8f, y + r * 0.05f}, {x + r * 0.8f, y + r * 0.05f}, colour, width);
            draw->AddTriangle({x, y + r * 0.85f}, {x - r * 0.55f, y + r * 0.2f}, {x + r * 0.55f, y + r * 0.2f}, colour,
                              1.0f);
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

void DrawIcon(ImDrawList* draw, Icon icon, ImVec2 centre, float radius, ImU32 colour)
{
    draw_icon(draw, icon, centre, radius, colour);
}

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

bool ColourDisc(const char* id, Ignis::Math::Vec2f& puck, float radius)
{
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 centre{min.x + radius, min.y + radius};
    ImGui::InvisibleButton(id, {radius * 2.0f, radius * 2.0f});
    bool        changed = false;
    const float reach   = radius - 5.0f;
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
    {
        puck    = {0.0f, 0.0f};
        changed = true;
    }
    else if (ImGui::IsItemActive() &&
             (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)))
    {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        float        x     = (mouse.x - centre.x) / (reach - 9.0f);
        float        y     = (centre.y - mouse.y) / (reach - 9.0f);
        const float  far   = std::max(std::sqrt(x * x + y * y), 1.0f);
        puck               = {x / far, y / far};
        changed            = true;
    }

    ImDrawList*   draw       = ImGui::GetWindowDrawList();
    constexpr int k_segments = 48;
    const float   thickness  = 9.0f;
    draw->AddCircleFilled(centre, reach, IM_COL32(40, 40, 44, 255), k_segments);
    for (int i = 0; i < k_segments; ++i)
    {
        const float a    = static_cast<float>(i) / k_segments * 2.0f * IM_PI;
        const float b    = static_cast<float>(i + 1) / k_segments * 2.0f * IM_PI;
        const ImU32 tint = ImColor::HSV(static_cast<float>(i) / k_segments, 0.6f, 0.85f);
        // Screen y runs down, so the angle is mirrored. A little overlap hides the seams.
        draw->PathArcTo(centre, reach, -b - 0.01f, -a, 4);
        draw->PathStroke(tint, 0, thickness);
    }
    draw->AddLine({centre.x - 5.0f, centre.y}, {centre.x + 5.0f, centre.y}, IM_COL32(255, 255, 255, 90));
    draw->AddLine({centre.x, centre.y - 5.0f}, {centre.x, centre.y + 5.0f}, IM_COL32(255, 255, 255, 90));
    // Within the ring, which it would otherwise hide.
    const float  travel = reach - thickness;
    const ImVec2 at{centre.x + puck.x * travel, centre.y - puck.y * travel};
    draw->AddLine(centre, at, IM_COL32(255, 255, 255, 170), 2.0f);
    draw->AddCircleFilled(at, 6.0f, IM_COL32_WHITE);
    draw->AddCircle(at, 6.0f, IM_COL32(0, 0, 0, 200), 0, 2.0f);
    return changed;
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
