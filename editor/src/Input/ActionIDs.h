#pragma once
#include <Ignis/Input/InputTypes.h>

namespace Ignis::AssetBrowserActions
{

constexpr ActionID k_nav_left        = action_id("AssetBrowser::NavLeft");
constexpr ActionID k_nav_right       = action_id("AssetBrowser::NavRight");
constexpr ActionID k_nav_up          = action_id("AssetBrowser::NavUp");
constexpr ActionID k_nav_down        = action_id("AssetBrowser::NavDown");
constexpr ActionID k_activate        = action_id("AssetBrowser::Activate");
constexpr ActionID k_clipboard_copy  = action_id("AssetBrowser::ClipboardCopy");
constexpr ActionID k_clipboard_cut   = action_id("AssetBrowser::ClipboardCut");
constexpr ActionID k_clipboard_paste = action_id("AssetBrowser::ClipboardPaste");
constexpr ActionID k_delete          = action_id("AssetBrowser::Delete");

} // namespace Ignis::AssetBrowserActions
