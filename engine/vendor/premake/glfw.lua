local root = _MAIN_SCRIPT_DIR .. "/engine/vendor/GLFW"

project "GLFW"
    kind "StaticLib"
    language "C"

    targetdir ("%{wks.location}/bin/" .. outputdir .. "/%{prj.name}")
    objdir    ("%{wks.location}/bin-int/" .. outputdir .. "/%{prj.name}")

    files {
        root .. "/include/GLFW/glfw3.h",
        root .. "/include/GLFW/glfw3native.h",
        root .. "/src/glfw_config.h",
        root .. "/src/context.c",
        root .. "/src/init.c",
        root .. "/src/input.c",
        root .. "/src/monitor.c",
        root .. "/src/vulkan.c",
        root .. "/src/window.c",
        root .. "/src/platform.c",
        root .. "/src/egl_context.c",
        root .. "/src/osmesa_context.c",
        root .. "/src/null_init.c",
        root .. "/src/null_monitor.c",
        root .. "/src/null_window.c",
        root .. "/src/null_joystick.c",
    }

    filter "system:linux"
        pic "On"
        systemversion "latest"
        staticruntime "On"

        files {
            root .. "/src/x11_init.c",
            root .. "/src/x11_monitor.c",
            root .. "/src/x11_window.c",
            root .. "/src/xkb_unicode.c",
            root .. "/src/posix_time.c",
            root .. "/src/posix_thread.c",
            root .. "/src/glx_context.c",
            root .. "/src/linux_joystick.c",
        }

        defines { "_GLFW_X11" }

    filter "system:macosx"
        pic "On"

        defines {
            "_GLFW_COCOA",
            "_CRT_SECURE_NO_WARNINGS",
        }

        files {
            root .. "/src/cocoa_init.m",
            root .. "/src/cocoa_joystick.h",
            root .. "/src/cocoa_joystick.m",
            root .. "/src/cocoa_monitor.m",
            root .. "/src/cocoa_platform.h",
            root .. "/src/macos_time.c",
            root .. "/src/cocoa_window.m",
            root .. "/src/nsgl_context.m",
            root .. "/src/posix_thread.c",
            root .. "/src/posix_module.c",
        }

        links {
            "CoreGraphics.framework",
            "IOKit.framework",
            "CoreFoundation.framework",
            "Cocoa.framework",
            "CoreVideo.framework",
        }

    filter "system:windows"
        systemversion "latest"
        staticruntime "On"

        files {
            root .. "/src/win32_init.c",
            root .. "/src/win32_joystick.c",
            root .. "/src/win32_monitor.c",
            root .. "/src/win32_time.c",
            root .. "/src/win32_thread.c",
            root .. "/src/win32_window.c",
            root .. "/src/wgl_context.c",
            root .. "/src/egl_context.c",
            root .. "/src/osmesa_context.c",
        }

        defines {
            "_GLFW_WIN32",
            "_CRT_SECURE_NO_WARNINGS",
        }

    filter { "files:**.m" }
        compileas "Objective-C"
        linkoptions { "-ObjC" }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "on"

    filter "configurations:Release"
        runtime "Release"
        optimize "on"

    filter "configurations:Dist"
        runtime "Release"
        optimize "on"
