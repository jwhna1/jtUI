#pragma once

// hui::IEffectProcessor —— jtUI 框架级音频效果处理抽象。
//
// 设计要点：
//   - 抽象 audio thread 上的"原地 process"操作，框架不耦合任何具体协议
//     （VST3 / VST2 / LV2 / AU 等），业务侧自行实现并通过 AudioEngine::
//     set_effect_processor 注册。
//   - 调用方约定（audio thread）：
//       1) 第一次 process 前必须 prepare(sr, ch, max_block_size)；
//       2) 之后每个 buffer 调 process(buf)，buf.samples 原地改写；
//       3) 卸载前 release()。
//   - 跨线程：AudioEngine 用 mutex 保护 set_/clear_，audio thread 每个 buffer
//     拿短锁复制 shared_ptr 后释放，process 时无锁；fx 析构发生在最后
//     shared_ptr 引用释放时（典型 = UI 线程 clear 后 audio thread 下一轮）。
//   - bypass 不在此接口内：bypass 是"链上某节点不参与"，由调用方在 process
//     调用前判断决定是否 dispatch，processor 实现不需要感知。
//
// 典型实现：
//   - EffectRack（多 slot 串联，自身亦是 IEffectProcessor）
//   - Vst3EffectProcessor（包装一个 VST3 IAudioProcessor 实例）
//
// 维护：曾能混 <jwhna1@gmail.com>

#include <string_view>

#include "hui/media/frame_types.hpp"

namespace hui {

class IEffectProcessor {
public:
    virtual ~IEffectProcessor() = default;

    // 准备 process 上下文。audio thread 首次 process 前调一次；当 sr / ch /
    // max_block_size 变更时也要重新调（实现侧应允许"prepare → prepare"重入，
    // 等价于先 release 再 prepare）。
    // 返回 false → engine 视为该 fx 未就绪，process 阶段跳过该 fx（degraded mode）。
    virtual bool prepare(int sample_rate, int channels, int max_block_size) = 0;

    // 释放 process 上下文。audio thread 卸载（或 engine stop / 换源时）调一次。
    // 调用后再调 process 是 UB（实现可 assert / 静默 return）。
    virtual void release() = 0;

    // 实际处理。buf.samples 是 interleaved float32（L/R/L/R/...），原地修改。
    // 实现应允许 channels / sample_rate 与 prepare 时不同的 buffer（典型策略：
    // 跳过、不 process，仅打日志）—— jtUI 端不保证 buffer 形状稳定，只在新 buffer
    // 来到时做格式适配。
    virtual void process(AudioBuffer& buf) = 0;

    // 插件/处理链声明的处理延迟，单位 samples/frames。默认 0。
    // Host 可用它做并行总线 PDC，避免 dry path 与 send/return path 轻微错位。
    [[nodiscard]] virtual int latency_samples() const noexcept {
        return 0;
    }

    // 显示名（UI / 日志用）。生命周期由实现保证：可以是 string literal、也可以
    // 是实现持有的 std::string；只要 IEffectProcessor 还活着，string_view 就有效。
    [[nodiscard]] virtual std::string_view display_name() const noexcept = 0;
};

}  // namespace hui
