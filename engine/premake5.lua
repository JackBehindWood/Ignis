project "IgnisEngine"
   kind "StaticLib"
   forge.project_defaults()
   
   pchheader "igpch.h"
	pchsource "src/igpch.cpp"

   files
   {
      "src/**.h",
      "src/**.cpp",
      "generated/**.cpp",
   }

   includedirs
   {
      "src",
      "vendor",
      _MAIN_SCRIPT_DIR .. "/engine/generated",

      "%{include_dirs.spdlog}",
      "%{include_dirs.GLFW}",
      "%{include_dirs.SPIRV_Cross}",
      "%{include_dirs.DXC}",
      "%{include_dirs.yaml_cpp}",
   }

   links
   {
      "GLFW",
      "SPIRV-Cross",
      "yaml-cpp",
   }

   defines
   {
      "_CRT_SECURE_NO_WARNINGS",
      "YAML_CPP_STATIC_DEFINE",
   }

   filter "options:imgui"
      defines    { "ENGINE_IMGUI" }
      includedirs { "%{include_dirs.imgui}", "%{include_dirs.imgui}/imgui", "%{include_dirs.imgui}/imgui/backends" }
      links      { "ImGui" }

   filter "system:macosx"
      --systemversion "latest"

      externalincludedirs { "%{include_dirs.metal}" }

      includedirs
      {
         "%{include_dirs.metal}",
      }

      libdirs { _MAIN_SCRIPT_DIR .. "/engine/vendor/dxc/lib" }

      links
      {
         "Foundation.framework",
         "Metal.framework",
         "QuartzCore.framework",
         "AppKit.framework",
         "IoKit.framework",
         "dxcompiler",
      }

      files { "src/IgnisBackend/**.mm" }  -- ensure these are included
      buildoptions { "-fobjc-arc" }  -- optional if using ARC

   filter "files:**.mm"
      enablepch "Off"
