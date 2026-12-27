local root = _MAIN_SCRIPT_DIR .. "/engine/vendor/imgui"

project "ImGui"
    kind "StaticLib"
    language "C++"
    cppdialect "C++17"

    targetdir ("%{wks.location}/bin/" .. outputdir .. "/%{prj.name}")
    objdir    ("%{wks.location}/bin-int/" .. outputdir .. "/%{prj.name}")

    files {
        root .. "/imgui.cpp",
        root .. "/imgui_draw.cpp",
        root .. "/imgui_tables.cpp",
        root .. "/imgui_widgets.cpp",
        root .. "/imgui_demo.cpp",
        root .. "/backends/imgui_impl_glfw.cpp",
    }

    includedirs {
        root,
        root .. "/backends",
        "%{include_dirs.GLFW}",
    }

    defines { "IMGUI_DEFINE_MATH_OPERATORS" }

    filter "system:macosx"
        files   { root .. "/backends/imgui_impl_metal.mm" }
        includedirs { "%{include_dirs.metal}" }


    filter "configurations:Debug"
        runtime "Debug"
        symbols "on"

    filter "configurations:Release"
        runtime "Release"
        optimize "on"

    filter "configurations:Dist"
        runtime "Release"
        optimize "on"
