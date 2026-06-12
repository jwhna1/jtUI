#pragma once

// hui::install_responsive_resize —— "响应式 UI"框架级助手。
//
// 解决的问题：早期 brand demo 的 main.cpp 用 constexpr 编译期常量做窗口尺寸定位，
// 结果用户最大化
// 窗口后 UI 仍画在原始 1440x900 区域内、右下大块黑色空区。把"订阅 resize ->
// 钳制最小尺寸 -> 写回业务的 size 变量 -> app.post 延后调 rebuild"这条管线
// 提到框架层，业务侧 1 行接入。
//
// 用法（典型 host run_app 末尾）：
//
//   auto rebuild_holder = std::make_shared<std::function<void()>>();
//   *rebuild_holder = [&window, ...]() { ... ; window.set_content(...); };
//   window.set_content(build_root(...));
//
//   hui::install_responsive_resize(app, window,
//       &g_window_w, &g_window_h, rebuild_holder);
//
// 业务侧仍保留对 g_window_w/h 与 rebuild_holder 的所有权。框架只挂事件 +
// 钳制 + 延后调用，不持有也不干预业务状态。
//
// 维护：曾能混 <jwhna1@gmail.com>

#include <cmath>
#include <functional>
#include <memory>

#include "hui/app/application.hpp"
#include "hui/app/window.hpp"
#include "hui/foundation/geometry.hpp"

namespace hui {

// 给业务侧的 logical size 变量装上 "window.on_resized() → app.post(rebuild)" 管线。
//
// out_logical_width / out_logical_height：业务侧维护的窗口宽高变量指针。resize
//   时框架写入新尺寸（先钳到 min_size 之上）。两者必须非空，否则函数 noop。
//
// rebuild_fn：业务的 rebuild 闭包（典型来自 shared_ptr<RebuildFn>）。框架在
//   resize 时通过 Application::post 延后调用 —— 直接在 resize callback 内 rebuild
//   会撞上仍在分发的 widget tree 析构栈（UAF）。post 保证延后到下一个 message
//   pump iteration。
//
// min_size：窗口逻辑尺寸下限。用户把窗口拖到比这还小时，框架把 out_* 钳在
//   下限，避免布局算出负宽 / 负高让 widget 显示崩溃。默认 640x480 是常规台式
//   App 的合理底线。
//
// 同尺寸短路：resize 通知重复抵达（典型场景：DPI 改变、focus 切换等触发的
//   伪 size 事件）时框架会比较新旧值，差距 < 0.5 logical px 直接早退，省一次
//   rebuild。
inline void install_responsive_resize(
    Application& app,
    Window&      window,
    float*       out_logical_width,
    float*       out_logical_height,
    std::shared_ptr<std::function<void()>> rebuild_fn,
    SizeF        min_size = SizeF{640.0F, 480.0F}) {
    if (out_logical_width == nullptr || out_logical_height == nullptr ||
        !rebuild_fn) {
        return;
    }
    Application* app_ptr = &app;
    window.on_resized().connect(
        [app_ptr, out_logical_width, out_logical_height,
         rebuild_fn, min_size](SizeF size) {
            const float new_w = (size.width  < min_size.width)
                ? min_size.width  : size.width;
            const float new_h = (size.height < min_size.height)
                ? min_size.height : size.height;
            // 同尺寸短路
            if (std::abs(new_w - *out_logical_width)  < 0.5F &&
                std::abs(new_h - *out_logical_height) < 0.5F) {
                return;
            }
            *out_logical_width  = new_w;
            *out_logical_height = new_h;
            if (app_ptr != nullptr && *rebuild_fn) {
                app_ptr->post(*rebuild_fn);
            }
        });
}

// 平行版本：给「一次构建 + 多次 layout」模式（典型 gallery）用。
//
// 与 install_responsive_resize 的区别：
//   - 后者要 rebuild_fn：每次 resize 重新生成整个 widget tree
//   - 本函数要 layout_fn：业务侧已经把所有 widget 都建好挂在 tree 里了，
//     resize 时只是 re-set 所有 widget 的 frame（widget 对象本身不重建）
//
// 适用场景：业务侧用大量 set_frame + section.apply_layout 而非 rebuild_holder
// 模式时（gallery / 简单 demo）。
//
// 用法：
//   auto layout_fn = [&] {
//       root_ptr->set_frame({0, 0, g_window_w, g_window_h});
//       title_bar_ptr->set_frame({0, 0, g_window_w, 48.0F});
//       ...
//       section.apply_layout(SectionLayout{... g_window_w, g_window_h ...});
//   };
//   layout_fn();
//   hui::install_responsive_layout(app, window, &g_window_w, &g_window_h, layout_fn);
inline void install_responsive_layout(
    Application& app,
    Window&      window,
    float*       out_logical_width,
    float*       out_logical_height,
    std::function<void()> layout_fn,
    SizeF        min_size = SizeF{640.0F, 480.0F}) {
    if (out_logical_width == nullptr || out_logical_height == nullptr ||
        !layout_fn) {
        return;
    }
    auto layout_shared = std::make_shared<std::function<void()>>(std::move(layout_fn));
    Application* app_ptr = &app;
    window.on_resized().connect(
        [app_ptr, out_logical_width, out_logical_height,
         layout_shared, min_size](SizeF size) {
            const float new_w = (size.width  < min_size.width)
                ? min_size.width  : size.width;
            const float new_h = (size.height < min_size.height)
                ? min_size.height : size.height;
            if (std::abs(new_w - *out_logical_width)  < 0.5F &&
                std::abs(new_h - *out_logical_height) < 0.5F) {
                return;
            }
            *out_logical_width  = new_w;
            *out_logical_height = new_h;
            if (app_ptr != nullptr && *layout_shared) {
                app_ptr->post(*layout_shared);
            }
        });
}

}  // namespace hui
