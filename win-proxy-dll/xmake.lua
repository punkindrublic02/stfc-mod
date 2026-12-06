target("stfc-community-patch")
do
    set_kind("shared")
    set_basename("version")
    local staged_output = os.getenv("STFC_MOD_OUTPUT_DIR")
    if staged_output and #staged_output > 0 then
        set_targetdir(staged_output)
    end
    add_files("src/*.cc")
    add_files("src/*.rc")
    add_files("src/version.def")
    add_deps("mods")
    set_exceptions("cxx")
    if is_plat("windows") then
        add_cxflags("/bigobj")
        add_links("Shell32.lib")
    end
    set_policy("build.optimization.lto", false)
    add_links("User32.lib", "Ole32.lib", "OleAut32.lib")
end
