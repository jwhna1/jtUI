#pragma once

// jtUI 框架级 UTF-8 / Unicode helper。
//
// 设计契约（v2.0.0 起所有 jtUI API 遵守）：
//   - 任何 jtUI API 吃 std::string 均按 UTF-8 解释，无例外
//   - 任何 jtUI API 返回 std::string 均承诺为 UTF-8
//   - 涉及文件系统的 std::string ↔ std::filesystem::path 转换走本 header 的
//     utf8_to_path / path_to_utf8，**禁止**隐式 fs::path(s) / p.string() 调用
//
// 为什么需要这层桥接：
//   - Windows 上 MSVC std::string ↔ fs::path 的隐式转换走系统 ANSI 代码页
//     （中文 Windows = CP936/GBK）。UTF-8 字节流被当 GBK 解码 → std::system_error
//     → terminate。中文路径 / 文件名一处理就崩。MinGW 上 libstdc++ 默认按 UTF-8
//     处理 std::string，恰好对，所以同一份代码 MinGW 跑得动、MSVC 直接挂。
//   - 解法：在 Windows 上显式走 Win32 MultiByteToWideChar(CP_UTF8) /
//     WideCharToMultiByte(CP_UTF8)，跨编译器一致。在 POSIX 上 std::string 本来
//     就是 UTF-8（POSIX 约定），透传。
//
// jtui::u8 字面量 helper（Phase 4 轻量版）：
//   写代码时用 `hui::u8("中文")` 比 `std::string{"中文"}` 更明示编码意图，
//   且未来若升级到 strong typedef U8String 不破坏调用点。当前实现是 std::string
//   透传，仅作语义标记 + 文档抓手用。
//
// 维护：曾能混 <jwhna1@gmail.com>
// 关联：[[framework-unicode-charset]] / [[jtui-msvc-portability]] 坑 3

#include <filesystem>
#include <string>
#include <string_view>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace hui {

// ─── 字符串编码转换 ─────────────────────────────────────────────────

#if defined(_WIN32)

// UTF-8 std::string → UTF-16 std::wstring。空串返回空 wstring。
// 无效 UTF-8 字节序列返回部分转换结果，不抛。
inline std::wstring utf8_to_wide(std::string_view s) {
    if (s.empty()) return {};
    const int n = ::MultiByteToWideChar(
        CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    ::MultiByteToWideChar(
        CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

// UTF-16 std::wstring → UTF-8 std::string。
inline std::string wide_to_utf8(std::wstring_view w) {
    if (w.empty()) return {};
    const int n = ::WideCharToMultiByte(
        CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
        nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(static_cast<std::size_t>(n), '\0');
    ::WideCharToMultiByte(
        CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
        s.data(), n, nullptr, nullptr);
    return s;
}

// UTF-8 std::string → std::filesystem::path（保证不走 ANSI 解码）。
inline std::filesystem::path utf8_to_path(std::string_view s) {
    return std::filesystem::path{utf8_to_wide(s)};
}

// std::filesystem::path → UTF-8 std::string（永远走 wstring，不走 .string()）。
inline std::string path_to_utf8(const std::filesystem::path& p) {
    return wide_to_utf8(p.native());
}

#else

// POSIX：std::string 默认即 UTF-8，wstring 用 mbsrtowcs/wcsrtombs 配合 locale，
// 但 jtUI 用 wstring 仅为 Windows API 桥接，POSIX 端不应触及 utf8_to_wide。
// 给同名 API 让跨平台代码统一；POSIX 实现仅为编译可过。
inline std::wstring utf8_to_wide(std::string_view) { return {}; }
inline std::string  wide_to_utf8(std::wstring_view) { return {}; }

inline std::filesystem::path utf8_to_path(std::string_view s) {
    return std::filesystem::path{std::string{s}};
}

inline std::string path_to_utf8(const std::filesystem::path& p) {
    return p.string();
}

#endif

// ─── 编码检测 / 转换（用于 metadata 解码）──────────────────────────

enum class TextEncoding {
    Unknown,
    Ascii,       // 全 ASCII（< 0x80）
    Utf8,        // 通过 UTF-8 字节序列校验
    Utf16Le,     // 含 UTF-16 LE BOM
    Utf16Be,     // 含 UTF-16 BE BOM
    Latin1,      // ISO-8859-1
    Gbk,         // 中文 Windows CP936，启发式 fallback
};

// 校验 byte 序列是否为合法 UTF-8。
inline bool is_valid_utf8(std::string_view s) noexcept {
    const auto* p = reinterpret_cast<const unsigned char*>(s.data());
    const auto* end = p + s.size();
    while (p < end) {
        const unsigned char b = *p++;
        if (b < 0x80U) continue;
        int extra = 0;
        unsigned int min = 0;
        if ((b & 0xE0U) == 0xC0U)      { extra = 1; min = 0x80U; }
        else if ((b & 0xF0U) == 0xE0U) { extra = 2; min = 0x800U; }
        else if ((b & 0xF8U) == 0xF0U) { extra = 3; min = 0x10000U; }
        else return false;
        if (p + extra > end) return false;
        unsigned int cp = b & ((0x7FU) >> extra);
        for (int i = 0; i < extra; ++i) {
            const unsigned char c = *p++;
            if ((c & 0xC0U) != 0x80U) return false;
            cp = (cp << 6U) | (c & 0x3FU);
        }
        if (cp < min) return false;             // overlong
        if (cp > 0x10FFFFU) return false;       // out of range
        if (cp >= 0xD800U && cp <= 0xDFFFU) return false;  // surrogate
    }
    return true;
}

// 启发式 detect。给 metadata 解码用：先看 BOM → 看 valid UTF-8 → 否则推测 GBK 或 Latin1。
inline TextEncoding detect_text_encoding(std::string_view s) noexcept {
    if (s.empty()) return TextEncoding::Ascii;
    const auto* p = reinterpret_cast<const unsigned char*>(s.data());
    // BOM 优先
    if (s.size() >= 2) {
        if (p[0] == 0xFFU && p[1] == 0xFEU) return TextEncoding::Utf16Le;
        if (p[0] == 0xFEU && p[1] == 0xFFU) return TextEncoding::Utf16Be;
    }
    if (s.size() >= 3 && p[0] == 0xEFU && p[1] == 0xBBU && p[2] == 0xBFU) {
        return TextEncoding::Utf8;
    }
    bool all_ascii = true;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (p[i] >= 0x80U) { all_ascii = false; break; }
    }
    if (all_ascii) return TextEncoding::Ascii;
    if (is_valid_utf8(s)) return TextEncoding::Utf8;
    // 含高位字节但非合法 UTF-8：中文音频文件常见为 GBK（CP936）
    // 这里启发式倾向 GBK，调用方可指定确切编码做精确解码。
    return TextEncoding::Gbk;
}

#if defined(_WIN32)

// 把任意编码的字节 → UTF-8 std::string。Windows 走 MultiByteToWideChar +
// WideCharToMultiByte 二跳；source_codepage 是 CP_ACP / 932 / 936 / 950 / 1252 等。
inline std::string transcode_to_utf8(std::string_view bytes,
                                     unsigned int source_codepage) {
    if (bytes.empty()) return {};
    const int n = ::MultiByteToWideChar(
        source_codepage, 0, bytes.data(), static_cast<int>(bytes.size()),
        nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    ::MultiByteToWideChar(
        source_codepage, 0, bytes.data(), static_cast<int>(bytes.size()),
        w.data(), n);
    return wide_to_utf8(w);
}

// 便利接口：根据 TextEncoding 选 codepage。
inline std::string transcode_to_utf8(std::string_view bytes, TextEncoding enc) {
    switch (enc) {
    case TextEncoding::Utf8:
    case TextEncoding::Ascii:
        return std::string{bytes};
    case TextEncoding::Latin1:
        return transcode_to_utf8(bytes, 28591U);  // CP_LATIN1
    case TextEncoding::Gbk:
        return transcode_to_utf8(bytes, 936U);    // CP_GBK
    case TextEncoding::Utf16Le: {
        if (bytes.size() < 2) return {};
        const auto* w = reinterpret_cast<const wchar_t*>(bytes.data() + 2);
        return wide_to_utf8(std::wstring_view{w, (bytes.size() - 2) / 2});
    }
    case TextEncoding::Utf16Be:
    case TextEncoding::Unknown:
    default:
        return std::string{bytes};  // 退化为透传
    }
}

#else

// POSIX：无系统 codepage 概念，仅支持 latin1 → UTF-8 朴素转换。其他编码透传。
// 业务侧实际主要在 Windows 上消费这条路径。
inline std::string transcode_to_utf8(std::string_view bytes, unsigned int) {
    return std::string{bytes};
}

inline std::string transcode_to_utf8(std::string_view bytes, TextEncoding enc) {
    if (enc != TextEncoding::Latin1) return std::string{bytes};
    std::string out;
    out.reserve(bytes.size());
    for (unsigned char c : bytes) {
        if (c < 0x80U) {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back(static_cast<char>(0xC0U | (c >> 6U)));
            out.push_back(static_cast<char>(0x80U | (c & 0x3FU)));
        }
    }
    return out;
}

#endif

// ─── 字面量 helper（Phase 4 轻量版）──────────────────────────────

// 显式 UTF-8 字面量标记。当前实现是 std::string 透传，仅用于明示编码意图。
// 用法：window.set_title(hui::u8("我的应用"));
inline std::string u8(std::string_view literal) {
    return std::string{literal};
}

}  // namespace hui
