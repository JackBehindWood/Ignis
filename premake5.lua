include "premake/forge.lua"

workspace "Ignis"
   location "build"
   configurations { "Debug", "Release", "Dist" }
   architecture "ARM64"
   multiprocessorcompile "on"
   startproject "IgnisEditor"

   filter "configurations:Debug"
      defines "IG_DEBUG"
      runtime "Debug"
      symbols "on"

   filter "configurations:Release"
      defines "IG_RELEASE"
      runtime "Release"
      optimize "on"

   filter "configurations:Dist"
      defines "IG_DIST"
      runtime "Release"
      optimize "on"

   filter {}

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
include_dirs["SPIRV_Cross"] = forge.include("SPIRV-Cross")
include_dirs["DXC"]         = _MAIN_SCRIPT_DIR .. "/engine/vendor/dxc/include"
include_dirs["yaml_cpp"]    = forge.include("yaml-cpp")
include_dirs["imgui"]       = _MAIN_SCRIPT_DIR .. "/engine/vendor"

local dialects = { ["yaml-cpp"] = "C++11", ["SPIRV-Cross"] = "C++17" }

forge.on_dependency(function(name, dependency)
    cppdialect(dialects[name])
    if name == "SPIRV-Cross" then
        -- Only the root folder is the library; subfolders are tests and samples.
        removefiles { dependency.dir .. "/main.cpp", dependency.dir .. "/*/**" }
    end
end)

group "Dependencies"
   forge.dependency_projects()
   dofile "engine/vendor/premake/glfw.lua"
   if _OPTIONS["imgui"] then
       dofile "engine/vendor/premake/imgui.lua"
   end
group ""

-- Include engine and editor premake files
include "engine"
include "tools/premake/scripts.lua"
include "editor"
include "tests"
