project "IgnisTests"
   kind "ConsoleApp"
   forge.project_defaults()

   files { "src/**.cpp" }

   -- Editor logic under test; tools/forge_plugin/boundaries.py reads the same list.
   for pattern in io.readfile("editor_sources.txt"):gmatch("%S+") do
      files { "../editor/src/" .. pattern }
   end

   includedirs
   {
      "vendor",
      _MAIN_SCRIPT_DIR .. "/engine/src",
      _MAIN_SCRIPT_DIR .. "/editor/src",
      _MAIN_SCRIPT_DIR .. "/engine/generated",
      "%{include_dirs.spdlog}",
      "%{include_dirs.SPIRV_Cross}",
      "%{include_dirs.yaml_cpp}",
      _MAIN_SCRIPT_DIR .. "/engine/vendor",
   }

   links { "IgnisEngine", "GLFW", "SPIRV-Cross", "yaml-cpp" }
   ignis_script_host()
   dependson { "Scripts_TestProject" }

   defines
   {
      "YAML_CPP_STATIC_DEFINE",
      'IG_ENGINE_SHADERS_DIR="' .. _MAIN_SCRIPT_DIR .. '/engine/shaders"',
      'IG_EDITOR_SHADERS_DIR="' .. _MAIN_SCRIPT_DIR .. '/editor/resources/shaders"',
      'IG_TEST_DATA_DIR="' .. _MAIN_SCRIPT_DIR .. '/tests/data"',
      'IG_TEST_SCRIPTS_DIR="' .. _MAIN_SCRIPT_DIR .. '/editor/projects/TestProject/build/bin/' .. outputdir .. '"',
   }

   filter "options:imgui"
      links { "ImGui" }

   filter "system:macosx"
      libdirs { _MAIN_SCRIPT_DIR .. "/engine/vendor/dxc/lib" }
      linkoptions { "-rpath " .. _MAIN_SCRIPT_DIR .. "/engine/vendor/dxc/lib" }
      links
      {
         "Foundation.framework",
         "Metal.framework",
         "QuartzCore.framework",
         "AppKit.framework",
         "IoKit.framework",
         "dxcompiler",
      }

   filter {}
