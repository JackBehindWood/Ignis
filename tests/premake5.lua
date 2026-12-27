project "IgnisTests"
   kind "ConsoleApp"
   forge.project_defaults()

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
