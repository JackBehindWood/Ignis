project "IgnisEngine"
   kind "StaticLib"
   language "C++"
   cppdialect "C++20"
   
   targetdir ("%{wks.location}/bin/" .. outputdir .. "/%{prj.name}")
	objdir ("%{wks.location}/bin-int/" .. outputdir .. "/%{prj.name}")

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
