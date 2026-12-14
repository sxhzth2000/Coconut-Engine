//
// TimeSystem: 引擎统一时间源
//
// 所有需要"随帧推进"的模块 (相机、动画、物理、UI 动画) 都应从这里取时间,
// 而不是各自用 steady_clock 计算, 否则不同模块的 delta 会不一致。
//

#pragma once

#include <chrono>
#include <cstdint>

namespace Coconut {

    class TimeSystem {
    public:
        TimeSystem() = default;

        // 每帧调用一次 (在逻辑更新之前)。
        // 第一帧的 delta 为 0, 避免出现一个巨大的初始跳变。
        void tick();

        // 上一帧到本帧的秒数 (已做平滑, 见 m_smoothed_delta)
        float deltaTime() const { return m_delta_time; }

        // 未平滑的原始 delta, 用于统计/性能分析
        float rawDeltaTime() const { return m_raw_delta_time; }

        // 从 startSystems() 到现在的总秒数
        float totalTime() const { return m_total_time; }

        // 平滑后的 FPS (基于 smoothed delta)
        float fps() const { return m_fps; }

        // 帧率上限 (0 = 不限制)。设为 >0 时 tick() 会睡到满足该帧率。
        void setTargetFrameRate(float fps);
        float targetFrameRate() const { return m_target_frame_rate; }

        // 已推进的帧数
        uint64_t frameCount() const { return m_frame_count; }

    private:
        using Clock = std::chrono::steady_clock;

        Clock::time_point m_last_tick{};
        Clock::time_point m_start_time{};

        bool  m_started{false};
        float m_delta_time{0.0f};      // 平滑后
        float m_raw_delta_time{0.0f};  // 原始
        float m_total_time{0.0f};
        float m_fps{0.0f};
        float m_target_frame_rate{0.0f};
        uint64_t m_frame_count{0};

        // 平滑系数: 越大越跟随原始值, 越小越平滑
        static constexpr float k_smoothing = 0.1f;
        // 单帧 delta 上限, 防止断点/卡顿后出现巨大跳变
        static constexpr float k_max_delta = 0.25f;
    };

}  // namespace Coconut
