#pragma once

#include <cstdarg>
#ifdef ENGINE_IMGUI
#include <imgui.h>
#include <imgui_internal.h>
#endif
#include <Ignis.h>
#include "UIUtils.h"
#include "UI/EditorPayloads.h"
#include "Logging/ConsoleSink.h"
#ifdef ENGINE_IMGUI
#include "UI/ComponentInspector.h"
#endif
#include "Commands/SceneCommands.h"
#include "Thumbnails/ThumbnailRenderer.h"
#include "EditorResourceCache.h"
#include "Asset/EditorAssetManager.h"
#include "Asset/AssetDirectoryModel.h"
#include "Asset/AssetClipboard.h"
#include "Asset/AssetBrowserCommands.h"
