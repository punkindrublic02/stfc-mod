target("mods")
do
    add_ldflags("-v")
    set_kind("static")
    add_files("src/**.cc")
    add_files("src/**.cpp")
    add_headerfiles("src/**.h")
    add_includedirs("src", { public = true })
    add_rules("protobuf.cpp")
    add_files("src/prime/proto/*.proto")

    local imgui_dir = "../third_party/imgui"
    add_files(imgui_dir .. "/*.cpp")
    add_files(imgui_dir .. "/backends/imgui_impl_dx11.cpp")
    add_files(imgui_dir .. "/backends/imgui_impl_win32.cpp")
    add_includedirs(imgui_dir, imgui_dir .. "/backends", { public = true })

    target("mods")
do
    add_ldflags("-v")
    set_kind("static")
    add_files("src/**.cc")
    add_files("src/**.cpp")
    add_headerfiles("src/**.h")
    add_includedirs("src", { public = true })
    add_rules("protobuf.cpp")
    add_files("src/prime/proto/*.proto")

    local imgui_dir = "../third_party/imgui"
    add_files(imgui_dir .. "/*.cpp")
    add_files(imgui_dir .. "/backends/imgui_impl_dx11.cpp")
    add_files(imgui_dir .. "/backends/imgui_impl_win32.cpp")
    add_includedirs(imgui_dir, imgui_dir .. "/backends", { public = true })

    local python_root = os.getenv("PYTHON_ROOT") or os.getenv("Python") or os.getenv("pythonLocation") or "C:/Python312"
    if os.isdir(python_root) then
        add_includedirs(path.join(python_root, "include"))
        add_linkdirs(path.join(python_root, "libs"))
        add_links("python312")
    end

    add_packages("spud", "nlohmann_json", "protobuf", "libil2cpp",
                 "eastl", "toml++", "spdlog", "simdutf", "cpr")

    add_linkdirs("src/il2cpp")
    add_links("GameAssembly")

    set_exceptions("cxx")
    add_defines("NOMINMAX")
    set_policy("build.optimization.lto", false)

    if is_mode("releasedbg") then
        add_defines("_MODDBG")
    end

    if is_plat("windows") then
        add_cxflags("/bigobj")
        add_syslinks("ws2_32", "rpcrt4", "runtimeobject", "shell32", "ole32", "oleaut32", "user32", "d3d11", "dxgi")
        add_defines("EASTL_DISABLE_NEW")
    elseif is_plat("macosx") then
        add_cxflags("-fms-extensions")
        add_files("src/*.mm")
    end

    set_policy("build.optimization.lto", true)
end


    add_packages("spud", "nlohmann_json", "protobuf", "libil2cpp",
                 "eastl", "toml++", "spdlog", "simdutf", "cpr")

    add_linkdirs("src/il2cpp")
    add_links("GameAssembly")

    set_exceptions("cxx")
    add_defines("NOMINMAX")
    set_policy("build.optimization.lto", false)

    if is_mode("releasedbg") then
        add_defines("_MODDBG")
    end

    if is_plat("windows") then
        add_cxflags("/bigobj")
        add_syslinks("ws2_32", "rpcrt4", "runtimeobject", "shell32", "ole32", "oleaut32", "user32", "d3d11", "dxgi")
        add_defines("EASTL_DISABLE_NEW")
    elseif is_plat("macosx") then
        add_cxflags("-fms-extensions")
        add_files("src/*.mm")
    end

    set_policy("build.optimization.lto", true)
end
