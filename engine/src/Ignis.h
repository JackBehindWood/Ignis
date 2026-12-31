#pragma once

// Foundation
#include "Ignis/Foundation/Foundation.h"

// Math
#include "Ignis/Math/Math.h"

// Core
#include "Ignis/Core/Base.h"
#include "Ignis/Core/IHTAnnotations.h"
#include "Ignis/Core/UUID.h"
#include "Ignis/Core/Application.h"
#include "Ignis/Core/Layer.h"
#include "Ignis/Core/Log.h"
#include "Ignis/Core/Assert.h"
#include "Ignis/Core/Timestep.h"
#include "Ignis/Core/Platform.h"

// Asset
#include "Ignis/Asset/Asset.h"
#include "Ignis/Asset/AssetHandle.h"
#include "Ignis/Asset/AssetRegistry.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Asset/Handlers/AssetHandler.h"

// Rendering
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/GRI/GRI.h"
#include "Ignis/Rendering/GRI/GRIDefinitions.h"
#include "Ignis/Rendering/GRI/GRIResource.h"
#include "Ignis/Asset/AssetShader.h"
#include "Ignis/Asset/AssetMesh.h"
#include "Ignis/Asset/AssetMaterial.h"
#include "Ignis/Asset/AssetTexture2D.h"
#include "Ignis/Rendering/Shaders/RenderShader.h"
#include "Ignis/Rendering/Resources/RenderMesh.h"
#include "Ignis/Rendering/Resources/RenderTexture2D.h"
#include "Ignis/Rendering/Materials/Material.h"

// Scene
#include "Ignis/Scene/Scene.h"
#include "Ignis/Scene/Entity.h"
#include "Ignis/Rendering/Pipeline/SceneRenderer.h"
#include "Ignis/Scene/Components/Components.h"

// Events
#include "Ignis/Events/Event.h"
#include "Ignis/Events/KeyEvent.h"
#include "Ignis/Events/MouseEvent.h"
#include "Ignis/Events/ApplicationEvent.h"

// Input
#include "Ignis/Input/InputTypes.h"
#include "Ignis/Input/InputContext.h"
#include "Ignis/Input/InputSystem.h"
