include "premake/forge.lua"

workspace "Ignis"
   location "build"
   configurations { "Debug", "Release", "Dist" }
   architecture "ARM64"
   multiprocessorcompile "on"
   startproject "IgnisEditor"

outputdir = "%{cfg.buildcfg}-%{cfg.system}-%{cfg.architecture}"

newoption {
    trigger     = "imgui",
    description = "Enable Dear ImGui integration (requires engine/vendor/imgui submodule)"
}

-- Include directories
include_dirs = {}
include_dirs["GLFW"]        = _MAIN_SCRIPT_DIR .. "/engine/vendor/GLFW/include"
include_dirs["spdlog"]      = _MAIN_SCRIPT_DIR .. "/engine/vendor/spdlog/include"
include_dirs["metal"]       = _MAIN_SCRIPT_DIR .. "/engine/vendor/metal-cpp"
include_dirs["SPIRV_Cross"] = _MAIN_SCRIPT_DIR .. "/engine/vendor/SPIRV-Cross"
include_dirs["DXC"]         = _MAIN_SCRIPT_DIR .. "/engine/vendor/dxc/include"
include_dirs["yaml_cpp"]    = _MAIN_SCRIPT_DIR .. "/engine/vendor/yaml-cpp/include"
include_dirs["imgui"]       = _MAIN_SCRIPT_DIR .. "/engine/vendor"

group "Dependencies"
   dofile "engine/vendor/premake/glfw.lua"
   dofile "engine/vendor/premake/spirv_cross.lua"
   dofile "engine/vendor/premake/yaml_cpp.lua"
   if _OPTIONS["imgui"] then
       dofile "engine/vendor/premake/imgui.lua"
   end
group ""

-- Include engine and editor premake files
include "engine"
include "editor"
include "tests"
