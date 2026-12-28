#pragma once

#include <cstdarg>
#ifdef ENGINE_IMGUI
#include <imgui.h>
#include <imgui_internal.h>
#endif
#include <Ignis.h>
#include "Utils/UIUtils.h"
#include "Assets/Browser/AssetDragPayload.h"
#include "Core/ConsoleSink.h"
#ifdef ENGINE_IMGUI
#include "UI/Panels/Editing/ComponentInspector.h"
#endif
#include "Commands/SceneCommands.h"
#include "Assets/Thumbnails/ThumbnailRenderer.h"
#include "Assets/EditorResourceCache.h"
#include "Assets/EditorAssetManager.h"
#include "Assets/AssetDirectoryModel.h"
#include "Assets/Browser/AssetClipboard.h"
#include "Assets/Browser/AssetBrowserCommands.h"
