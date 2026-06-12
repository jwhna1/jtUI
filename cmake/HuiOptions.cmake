include_guard(GLOBAL)

function(hui_configure_global_options)
    if(WIN32)
        add_compile_definitions(
            WIN32_LEAN_AND_MEAN
            NOMINMAX
            _CRT_SECURE_NO_WARNINGS
            # M1.16: 全局 UNICODE 定义。MinGW toolchain 文件已经加，但 MSVC 默认
            # 不加，会导致 main.cpp 的 wWinMain 入口跟 CRT 期望的 WinMain 不匹配
            # link error。这两个宏让 Windows API 全部解析为 wide 版本（W 后缀）。
            UNICODE
            _UNICODE
        )
    endif()
    # M1.16: MSVC 默认按系统代码页（中文系统 = 936 GBK）读源文件，但 jtUI 源码
    # 全部 UTF-8（含大量中文注释）。不加 /utf-8 会让 MSVC 把 UTF-8 字节当 GBK 解
    # 释，注释行错位 → 后续所有代码语法解析挂掉。/utf-8 同时设 source 和 exec
    # charset 为 UTF-8，是 MSVC 项目国际化的必备 flag。
    if(MSVC)
        add_compile_options(/utf-8)
    endif()
endfunction()

function(hui_configure_target target)
    target_compile_features(${target} PUBLIC cxx_std_20)
    hui_enable_warnings(${target})
endfunction()
