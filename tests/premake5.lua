project "IgnisTests"
   kind "ConsoleApp"
   language "C++"
   cppdialect "C++20"

   targetdir ("%{wks.location}/bin/" .. outputdir .. "/%{prj.name}")
   objdir    ("%{wks.location}/bin-int/" .. outputdir .. "/%{prj.name}")

   files
   {
      "src/**.cpp",
      _MAIN_SCRIPT_DIR .. "/engine/src/Ignis/Core/UUID.cpp",
   }

   includedirs
   {
      "vendor",
      _MAIN_SCRIPT_DIR .. "/engine/src",
   }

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
