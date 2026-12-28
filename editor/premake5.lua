project "IgnisEditor"
    kind "ConsoleApp"
    forge.project_defaults()
   
    pchheader "edpch.h"
    pchsource "src/edpch.cpp"

    files
    {
        "src/**.h",
        "src/**.cpp"
    }

    includedirs
    {
        _MAIN_SCRIPT_DIR .. "/engine/src",
        _MAIN_SCRIPT_DIR .. "/engine/vendor",
        _MAIN_SCRIPT_DIR .. "/engine/generated",
        "%{include_dirs.spdlog}",
        "%{include_dirs.GLFW}",
        "%{include_dirs.yaml_cpp}",
        "src",
        "vendor",
    }

    links { "IgnisEngine", "GLFW", "SPIRV-Cross", "yaml-cpp" }
    ignis_script_host()

    defines
    {
        "_CRT_SECURE_NO_WARNINGS",
        "YAML_CPP_STATIC_DEFINE",
        'IG_REPO_DIR="' .. _MAIN_SCRIPT_DIR .. '"',
        'IG_OUTPUT_DIR="' .. outputdir .. '"',
    }

    filter "options:not imgui"
        removefiles { "src/UI/**" }

    filter "options:imgui"
        defines    { "ENGINE_IMGUI" }
        includedirs { "%{include_dirs.imgui}", "%{include_dirs.imgui}/imgui", "%{include_dirs.imgui}/imgui/backends" }
        links      { "ImGui" }

    filter "system:macosx"
        --systemversion "latest"

        externalincludedirs { "%{include_dirs.metal}" }

        libdirs { _MAIN_SCRIPT_DIR .. "/engine/vendor/dxc/lib" }

        linkoptions { "-rpath @executable_path/../../../../engine/vendor/dxc/lib" }

        links
        {
            "Foundation.framework",
            "Metal.framework",
            "QuartzCore.framework",
            "AppKit.framework",
            "IoKit.framework",
            "dxcompiler",
        }
