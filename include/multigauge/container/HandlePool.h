#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace mg {

template <typename T, typename Handle> class HandlePool {
public:
    /* ----- TYPES ----- */

    using ValueType = T;
    using HandleType = Handle;

    /// @brief Creates a pool whose newly allocated slots begin at
    /// `initialGeneration`.
    explicit HandlePool(std::uint32_t initialGeneration = InitialGeneration) noexcept
        : initialGeneration_(initialGeneration == 0 ? InitialGeneration : initialGeneration) {}

    /* ----- ITERATORS ----- */

    auto begin() noexcept { return values_.begin(); }

    auto begin() const noexcept { return values_.begin(); }

    auto end() noexcept { return values_.end(); }

    auto end() const noexcept { return values_.end(); }

    /* ----- CAPACITY ----- */

    [[nodiscard]]
    std::size_t size() const noexcept {
        return values_.size();
    }

    [[nodiscard]]
    bool empty() const noexcept {
        return values_.empty();
    }

    /* ----- MODIFIERS ----- */

    /// @brief Removes all values and invalidates their handles.
    void clear() {
        values_.clear();
        valueToSlot_.clear();
        freeSlot_ = NoSlot;
        for (std::size_t i = slots_.size(); i > 0; --i) {
            const auto index = static_cast<std::uint32_t>(i - 1);
            Slot& slot = slots_[index];
            if (slot.occupied) invalidate(slot);
            if (slot.generation != 0) linkFreeSlot(index);
        }
    }

    Handle add(T value) { return emplace(std::move(value)); }

    /// @brief Adds a value, or returns an invalid handle if the handle space is exhausted.
    /// T must be nothrow move constructible or copyable for the vector growth
    /// to retain existing values on allocation or construction failure.
    template <typename... Args> Handle emplace(Args&&... args) {
        if (slots_.empty()) freeSlot_ = NoSlot;
        const bool reuse = freeSlot_ != NoSlot;
        if (!reuse && slots_.size() >= NoSlot) return {};
        const auto slotIndex = reuse ? freeSlot_ : static_cast<std::uint32_t>(slots_.size());
        const auto generation = reuse ? slots_[slotIndex].generation : initialGeneration_;
        const Handle handle = Handle::make(slotIndex, generation);
        if (!handle.valid() || handle.slot() != slotIndex || handle.generation() != generation) {
            return {};
        }

        const auto valueIndex = static_cast<std::uint32_t>(values_.size());
        if (!reuse) slots_.push_back({0, generation, false});
        try {
            valueToSlot_.push_back(slotIndex);
            values_.emplace_back(std::forward<Args>(args)...);
        } catch (...) {
            if (valueToSlot_.size() > valueIndex) valueToSlot_.pop_back();
            if (!reuse) slots_.pop_back();
            throw;
        }

        Slot& slot = slots_[slotIndex];
        if (reuse) freeSlot_ = slot.index;
        slot.index = valueIndex;
        slot.occupied = true;

        return handle;
    }

    bool remove(Handle handle) {
        Slot* slot = findSlot(handle);

        if (!slot) return false;

        const std::uint32_t removedSlot = handle.slot();
        const std::uint32_t removeIndex = slot->index;
        const std::uint32_t lastIndex = static_cast<std::uint32_t>(values_.size() - 1);

        if (removeIndex != lastIndex) {
            values_[removeIndex] = std::move(values_[lastIndex]);

            const std::uint32_t movedSlot = valueToSlot_[lastIndex];

            valueToSlot_[removeIndex] = movedSlot;
            slots_[movedSlot].index = removeIndex;
        }

        values_.pop_back();
        valueToSlot_.pop_back();

        invalidate(*slot);
        if (slot->generation != 0) linkFreeSlot(removedSlot);

        return true;
    }

    /* ----- ACCESS ----- */

    [[nodiscard]]
    T* get(Handle handle) noexcept {
        Slot* slot = findSlot(handle);
        return slot ? &values_[slot->index] : nullptr;
    }

    [[nodiscard]]
    const T* get(Handle handle) const noexcept {
        const Slot* slot = findSlot(handle);
        return slot ? &values_[slot->index] : nullptr;
    }

    [[nodiscard]]
    bool exists(Handle handle) const noexcept {
        return findSlot(handle) != nullptr;
    }

private:
    /* ----- TYPES ----- */

    struct Slot {
        // Dense value index when occupied; next free slot otherwise.
        std::uint32_t index = 0;
        std::uint32_t generation = InitialGeneration;
        bool occupied = false;
    };

    /* ----- CONSTANTS ----- */

    static constexpr std::uint32_t InitialGeneration = 1;
    static constexpr std::uint32_t NoSlot = std::numeric_limits<std::uint32_t>::max();

    /* ----- INTERNAL HELPERS ----- */

    static void invalidate(Slot& slot) noexcept {
        slot.occupied = false;
        const auto generation = slot.generation + 1;
        // Retire exhausted slots so an old handle cannot become valid again.
        slot.generation = Handle::make(0, generation).generation() == generation
            ? generation : 0;
    }

    void linkFreeSlot(std::uint32_t index) noexcept {
        slots_[index].index = freeSlot_;
        freeSlot_ = index;
    }

    [[nodiscard]]
    Slot* findSlot(Handle handle) noexcept {
        if (!handle.valid()) return nullptr;

        const std::uint32_t slotIndex = handle.slot();

        if (slotIndex >= slots_.size()) return nullptr;

        Slot& slot = slots_[slotIndex];

        if (!slot.occupied) return nullptr;

        if (slot.generation != handle.generation()) return nullptr;

        return &slot;
    }

    [[nodiscard]]
    const Slot* findSlot(Handle handle) const noexcept {
        if (!handle.valid()) return nullptr;

        const std::uint32_t slotIndex = handle.slot();

        if (slotIndex >= slots_.size()) return nullptr;

        const Slot& slot = slots_[slotIndex];

        if (!slot.occupied) return nullptr;

        if (slot.generation != handle.generation()) return nullptr;

        return &slot;
    }

    /* ----- DATA ----- */

    std::vector<T> values_;
    std::vector<Slot> slots_;
    std::vector<std::uint32_t> valueToSlot_;
    std::uint32_t freeSlot_ = NoSlot;
    std::uint32_t initialGeneration_ = InitialGeneration;
};

} // namespace mg
