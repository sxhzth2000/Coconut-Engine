//
// TimeSystem 实现
//

#include "time_system.h"

#include <thread>

namespace Coconut {

    void TimeSystem::tick() {
        const Clock::time_point now = Clock::now();

        // 第一帧: 只记录起点, delta 保持 0
        if (!m_started) {
            m_start_time   = now;
            m_last_tick    = now;
            m_started      = true;
            m_raw_delta_time = 0.0f;
            m_delta_time     = 0.0f;
            m_total_time     = 0.0f;
            m_fps            = 0.0f;
            ++m_frame_count;
            return;
        }

        // 1. 原始 delta (秒)
        float raw_delta =
            std::chrono::duration<float>(now - m_last_tick).count();

        // 2. 限幅: 调试断点、窗口拖动、加载卡顿会造成巨大 delta,
        //    直接用会让相机瞬移、动画跳帧。
        if (raw_delta > k_max_delta) {
            raw_delta = k_max_delta;
        }
        if (raw_delta < 0.0f) {
            raw_delta = 0.0f;
        }

        m_raw_delta_time = raw_delta;
        m_last_tick      = now;

        // 3. 指数平滑, 让基于 delta 的运动更稳定
        if (m_frame_count == 1) {
            m_delta_time = raw_delta;
        } else {
            m_delta_time = m_delta_time * (1.0f - k_smoothing) + raw_delta * k_smoothing;
        }

        // 4. 累计总时长与帧数
        m_total_time += raw_delta;
        ++m_frame_count;

        // 5. FPS 用原始 delta 计算更准确, 再做同样的平滑
        const float instant_fps = raw_delta > 1e-6f ? 1.0f / raw_delta : 0.0f;
        if (m_frame_count == 2) {
            m_fps = instant_fps;
        } else if (instant_fps > 0.0f) {
            m_fps = m_fps * (1.0f - k_smoothing) + instant_fps * k_smoothing;
        }

        // 6. 帧率上限 (可选): 睡到目标帧时间
        if (m_target_frame_rate > 0.0f) {
            const float target_delta = 1.0f / m_target_frame_rate;
            const float elapsed =
                std::chrono::duration<float>(Clock::now() - m_last_tick).count();
            if (elapsed < target_delta) {
                const auto sleep_ns = static_cast<long long>((target_delta - elapsed) * 1e9f);
                std::this_thread::sleep_for(std::chrono::nanoseconds(sleep_ns));
            }
        }
    }

    void TimeSystem::setTargetFrameRate(float fps) {
        if (fps < 0.0f) {
            fps = 0.0f;
        }
        m_target_frame_rate = fps;
    }

}  // namespace Coconut
