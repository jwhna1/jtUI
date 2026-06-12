#pragma once

// jtUI Signal/Slot 框架级实现（RAII 句柄版）。
//
// 设计要点：
//   - Signal<Args...> 是发布订阅源，作为类的固定成员存在（禁拷贝禁移动，
//     身份等于内存地址）。
//   - connect() 返回 [[nodiscard]] ScopedConnection；监听者持有该句柄作为成员，
//     析构时自动 disconnect。
//   - Signal 析构时通过共享 ControlBlock 把 alive_ 置 false。任何 ScopedConnection
//     在自己析构 disconnect 之前先 check 该 flag，已死则立即 bail，永不访问
//     已销毁 Signal 的内部 vector。
//
// 这是 [[jtui-shutdown-destruction-race]] 关闭期 Signal vector UAF 的框架级
// 根除方案（修法 A：ScopedConnection RAII + alive_token），取代过渡性的修法 B。
//
// 兼容性：本次为破坏式 API 变更 —— 旧的 ConnectionId 句柄与 public disconnect()
// 已移除。所有调用方需迁移到 ScopedConnection 模式。
//
// 维护：曾能混 <jwhna1@gmail.com>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace hui {

// 类型擦除 RAII 连接句柄。无关 Signal<Args...> 的模板参数，业务侧统一存
// hui::ScopedConnection 即可，不需要拼模板类型。
class ScopedConnection {
public:
    ScopedConnection() noexcept = default;

    // alive 是源 Signal 的存活弱引用；disconnect_fn 持有 Signal* + slot id。
    // 调用前由 ScopedConnection 自己先 check alive，因此 disconnect_fn 自身
    // 不必再 check。
    ScopedConnection(std::weak_ptr<bool> alive,
                     std::function<void()> disconnect_fn) noexcept
        : alive_(std::move(alive)),
          disconnect_(std::move(disconnect_fn)) {}

    ~ScopedConnection() { release(); }

    ScopedConnection(const ScopedConnection&)            = delete;
    ScopedConnection& operator=(const ScopedConnection&) = delete;

    ScopedConnection(ScopedConnection&& other) noexcept
        : alive_(std::move(other.alive_)),
          disconnect_(std::move(other.disconnect_)) {
        other.alive_.reset();
        other.disconnect_ = nullptr;
    }

    ScopedConnection& operator=(ScopedConnection&& other) noexcept {
        if (this != &other) {
            release();
            alive_      = std::move(other.alive_);
            disconnect_ = std::move(other.disconnect_);
            other.alive_.reset();
            other.disconnect_ = nullptr;
        }
        return *this;
    }

    // 提前显式断开。可重入调用，二次 release 是 no-op。
    void release() noexcept {
        if (!disconnect_) return;
        // 关键防护：源 Signal 已析构 -> alive flag 为 false -> 直接 bail。
        // 这是关闭析构序 UAF 的根治点。
        if (auto alive = alive_.lock(); alive && *alive) {
            try {
                disconnect_();
            } catch (...) {
                // 反订阅永不抛
            }
        }
        alive_.reset();
        disconnect_ = nullptr;
    }

    [[nodiscard]] bool connected() const noexcept {
        if (!disconnect_) return false;
        auto alive = alive_.lock();
        return alive && *alive;
    }

private:
    std::weak_ptr<bool>   alive_      {};
    std::function<void()> disconnect_ {};
};

template <typename... Args>
class Signal {
public:
    using Slot = std::function<void(Args...)>;

    Signal()
        : alive_(std::make_shared<bool>(true)) {}

    ~Signal() {
        if (alive_) {
            *alive_ = false;
        }
    }

    Signal(const Signal&)            = delete;
    Signal& operator=(const Signal&) = delete;
    Signal(Signal&&)                 = delete;
    Signal& operator=(Signal&&)      = delete;

    // Fire-and-forget 永久订阅。典型用法：button.on_clicked().connect(lambda)、
    // theme.on_changed().connect(lambda)，监听者与发布者同生共死，无需句柄。
    // 注：必须返回 void —— 若返回 ScopedConnection 临时值，调用点不接收时立即析构
    // 触发 release()，导致刚注册的 slot 被立即反注册（按钮点击失效）。
    void connect(Slot slot) {
        const std::size_t id = next_id_++;
        slots_.push_back(Entry{id, std::move(slot)});
    }

    // 可断开订阅，返回 RAII 句柄。业务侧必须保存返回值（成员变量 / 局部变量），
    // 句柄析构时通过 alive_token 安全 disconnect —— 关闭析构序里若源 Signal
    // 已先析构，自动 bail 不触碰已死的 slot vector。
    // 用法：member  ScopedConnection conn_;
    //       ctor    conn_ = engine.on_state_changed().connect_scoped(lambda);
    ScopedConnection connect_scoped(Slot slot) {
        const std::size_t id = next_id_++;
        slots_.push_back(Entry{id, std::move(slot)});
        std::weak_ptr<bool> alive_weak = alive_;
        return ScopedConnection{
            std::move(alive_weak),
            [this, id]() { this->disconnect_internal(id); }};
    }

    void emit(Args... args) {
        // emit 期间 listener 内部可能间接 disconnect 自己 -> 改容器；
        // 复制快照防迭代器失效。
        std::vector<Entry> snapshot = slots_;
        for (const auto& entry : snapshot) {
            entry.callback(args...);
        }
    }

    [[nodiscard]] bool        empty() const noexcept { return slots_.empty(); }
    [[nodiscard]] std::size_t size()  const noexcept { return slots_.size();  }

private:
    void disconnect_internal(std::size_t id) {
        slots_.erase(
            std::remove_if(
                slots_.begin(),
                slots_.end(),
                [id](const Entry& entry) { return entry.id == id; }),
            slots_.end());
    }

    struct Entry {
        std::size_t id;
        Slot        callback;
    };

    std::size_t           next_id_ {1};
    std::vector<Entry>    slots_   {};
    std::shared_ptr<bool> alive_;
};

}  // namespace hui
