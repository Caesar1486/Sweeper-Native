-- Sweeper · LeviLamina native mod
-- 结构参照官方模板 LiteLDev/levilamina-mod-template，target 名、文件集合、打包版本按本项目改。
add_rules("mode.debug", "mode.release")

add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")

option("target_type")
    set_default("server")
    set_values("server", "client")
option_end()

add_requires("levilamina", {configs = {target_type = get_config("target_type")}})
add_requires("levibuildscript")

if not has_config("vs_runtime") then
    set_runtimes("MD")
end

target("Sweeper")
    add_rules("@levibuildscript/linkrule")
    add_rules("@levibuildscript/modpacker", {modVersion = "2.0.0"}) -- 固定打包版本，否则 git describe 回落到 0.0.0
    if is_plat("windows") then
        add_defines("NOMINMAX", "UNICODE", "_HAS_CXX23=1")
        add_defines("LL_MEMORY_OPERATORS") -- 让 src/memory.cpp 生效，否则 LL 拒绝加载
        set_exceptions("none") -- 与 /EHa 冲突；本项目内部完全不使用异常
        add_cxflags("/EHa", "/utf-8", "/W4", "/w44265", "/w44289", "/w44296", "/w45263",
                    "/w44738", "/w45204")
        -- LL 源码要用 clang-cl 才能编出 SDK 头/导入库（MSVC 解析不了它的 typename 写法）
        set_toolchains("clang-cl")
    end
    add_packages("levilamina")
    set_kind("shared")
    set_languages("c++20") -- 模板是 C++20，不擅自提到 23
    -- 发布版不带调试符号：原来固定 set_symbols("debug")，产出的 dll 旁边会多一个 5.9 MB 的 pdb，
    -- 玩家只需要 dll，pdb 白占体积
    if is_mode("debug") then
        set_symbols("debug")
    else
        set_symbols("hidden")
    end
    add_headerfiles("src/**.h")
    add_files("src/**.cpp")
    add_includedirs("src")
