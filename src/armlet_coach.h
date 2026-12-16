#pragma once
#include <algorithm>
#include <chrono>
#include <deque>
#include <cstddef>

namespace armlet_coach {

// A small bounded FIFO inspired by the standalone data-structure utilities in SilkMemory.
// It deliberately owns values and never exposes game-process or memory access.
template <typename T>
class BoundedQueue {
public:
    explicit BoundedQueue(std::size_t capacity = 8) : capacity_(capacity ? capacity : 1) {}
    bool Push(const T& value) {
        if (items_.size() >= capacity_) items_.pop_front();
        items_.push_back(value);
        return true;
    }
    bool TryPop(T& value) {
        if (items_.empty()) return false;
        value = items_.front();
        items_.pop_front();
        return true;
    }
    std::size_t Size() const { return items_.size(); }
    bool Empty() const { return items_.empty(); }
    void Clear() { items_.clear(); }
private:
    std::size_t capacity_;
    std::deque<T> items_;
};

enum class HealthAdvice { Unavailable, Normal, Low };

inline HealthAdvice EvaluateHealth(int health, int threshold) {
    if (health < 0) return HealthAdvice::Unavailable;
    return health <= threshold ? HealthAdvice::Low : HealthAdvice::Normal;
}

class RhythmTimer {
public:
    using Clock = std::chrono::steady_clock;

    void Start(float intervalSeconds) {
        interval_ = ClampInterval(intervalSeconds);
        running_ = true;
        nextCue_ = Clock::now() + std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<float>(interval_));
    }
    void Stop() { running_ = false; }
    bool IsRunning() const { return running_; }
    float SecondsUntilCue() const {
        if (!running_) return 0.0f;
        const auto remaining = std::chrono::duration<float>(nextCue_ - Clock::now()).count();
        return (std::max)(0.0f, remaining);
    }
    bool ConsumeCueIfDue(float intervalSeconds) {
        if (!running_ || Clock::now() < nextCue_) return false;
        interval_ = ClampInterval(intervalSeconds);
        const auto now = Clock::now();
        nextCue_ = now + std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<float>(interval_));
        cueHistory_.Push(now);
        return true;
    }
    std::size_t RecentCueCount() const { return cueHistory_.Size(); }
private:
    static float ClampInterval(float value) {
        return (std::max)(0.5f, (std::min)(3.0f, value));
    }
    bool running_ = false;
    float interval_ = 0.8f;
    Clock::time_point nextCue_{};
    BoundedQueue<Clock::time_point> cueHistory_{8};
};

} // namespace armlet_coach
