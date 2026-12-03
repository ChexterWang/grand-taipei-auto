#pragma once
#include <array>
#include <cstddef>

namespace gta::core {

/// Fixed-capacity zero-heap-allocation object pool using O(1) swap-and-pop removal.
/// Demonstrates C++ Templates, fixed arrays, and constant-time complexity for real-time loops.
template <typename T, std::size_t Capacity>
class FixedPool {
public:
    static constexpr std::size_t maxCapacity() noexcept { return Capacity; }

    bool push(const T& item) {
        if (count_ >= Capacity) return false;
        data_[count_++] = item;
        return true;
    }

    bool push(T&& item) {
        if (count_ >= Capacity) return false;
        data_[count_++] = std::move(item);
        return true;
    }

    /// O(1) swap-and-pop removal (does not preserve order; ideal for particles & bullets).
    void eraseSwap(std::size_t index) {
        if (index >= count_) return;
        if (index + 1 < count_) {
            data_[index] = std::move(data_[count_ - 1]);
        }
        --count_;
    }

    /// Remove all elements matching pred(item) in a single O(N) pass with zero heap allocations.
    template <typename Predicate>
    void removeIf(Predicate&& pred) {
        std::size_t i = 0;
        while (i < count_) {
            if (pred(data_[i])) {
                eraseSwap(i);
            } else {
                ++i;
            }
        }
    }

    void clear() noexcept { count_ = 0; }
    std::size_t size() const noexcept { return count_; }
    bool empty() const noexcept { return count_ == 0; }

    T& operator[](std::size_t i) noexcept { return data_[i]; }
    const T& operator[](std::size_t i) const noexcept { return data_[i]; }

    T* begin() noexcept { return data_.data(); }
    T* end() noexcept { return data_.data() + count_; }
    const T* begin() const noexcept { return data_.data(); }
    const T* end() const noexcept { return data_.data() + count_; }

private:
    std::array<T, Capacity> data_{};
    std::size_t count_ = 0;
};

} // namespace gta::core
