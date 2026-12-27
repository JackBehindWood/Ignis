project "IgnisTests"
   kind "ConsoleApp"
   forge.project_defaults()

   files { "src/**.cpp" }

   includedirs
   {
      "vendor",
      _MAIN_SCRIPT_DIR .. "/engine/src",
      _MAIN_SCRIPT_DIR .. "/engine/generated",
      "%{include_dirs.spdlog}",
      "%{include_dirs.SPIRV_Cross}",
      "%{include_dirs.yaml_cpp}",
      _MAIN_SCRIPT_DIR .. "/engine/vendor",
   }

   links { "IgnisEngine", "GLFW", "SPIRV-Cross", "yaml-cpp" }

   defines
   {
      "YAML_CPP_STATIC_DEFINE",
      'IG_ENGINE_SHADERS_DIR="' .. _MAIN_SCRIPT_DIR .. '/engine/shaders"',
      'IG_TEST_DATA_DIR="' .. _MAIN_SCRIPT_DIR .. '/tests/data"',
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
