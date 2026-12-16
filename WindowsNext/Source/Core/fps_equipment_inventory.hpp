#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mtb::fps {

// Game-defined item IDs and abstract resource counters only. This module
// contains no real equipment specifications or projectile simulation.
enum class ItemResource : std::uint8_t { Unlimited, Limited };
struct EquipmentItem {
    std::uint64_t item_id = 0;
    ItemResource resource = ItemResource::Unlimited;
    std::uint32_t loaded_capacity = 0;
    std::uint32_t reserve_capacity = 0;
    std::uint32_t loaded = 0;
    std::uint32_t reserve = 0;

    [[nodiscard]] bool valid() const noexcept {
        if (item_id == 0) return false;
        switch (resource) {
        case ItemResource::Unlimited:
            return loaded_capacity==0 && reserve_capacity==0 && loaded==0 && reserve==0;
        case ItemResource::Limited:
            return loaded_capacity>0 && loaded_capacity<=1000000U &&
                   reserve_capacity<=1000000U &&
                   loaded<=loaded_capacity && reserve<=reserve_capacity;
        }
        return false;
    }
};

enum class ItemUseResult : std::uint8_t {
    Used, NoSelection, InvalidAmount, InsufficientResource
};

class EquipmentInventory final {
public:
    static constexpr std::size_t maximum_slots = 8U;
private:
    std::array<std::optional<EquipmentItem>,maximum_slots> slots_{};
    std::optional<std::size_t> selected_{};

    void select_first() noexcept {
        selected_.reset();
        for (std::size_t index=0;index<slots_.size();++index) {
            if (slots_[index]) { selected_=index;return; }
        }
    }
public:
    [[nodiscard]] std::optional<std::size_t> selected_slot() const noexcept {
        return selected_;
    }
    // Snapshot by value: callers cannot bypass validation by mutating a slot.
    [[nodiscard]] std::optional<EquipmentItem> item(std::size_t slot) const noexcept {
        return slot<slots_.size()?slots_[slot]:std::nullopt;
    }
    [[nodiscard]] std::size_t count() const noexcept {
        std::size_t result=0;
        for (const auto& slot:slots_) if (slot) ++result;
        return result;
    }

    // One instance of each game-defined ID; occupied slots are never
    // implicitly overwritten. Empty inventory auto-selects its first item.
    [[nodiscard]] bool equip(std::size_t slot,const EquipmentItem& item_value) noexcept {
        if (slot>=slots_.size() || slots_[slot] || !item_value.valid()) return false;
        for (const auto& existing:slots_)
            if (existing && existing->item_id==item_value.item_id) return false;
        slots_[slot]=item_value;
        if (!selected_) selected_=slot;
        return true;
    }
    [[nodiscard]] bool select(std::size_t slot) noexcept {
        if (slot>=slots_.size() || !slots_[slot]) return false;
        selected_=slot;
        return true;
    }
    [[nodiscard]] bool remove(std::size_t slot) noexcept {
        if (slot>=slots_.size() || !slots_[slot]) return false;
        slots_[slot].reset();
        if (selected_ && *selected_==slot) select_first();
        return true;
    }
    void clear() noexcept {
        slots_={};
        selected_.reset();
    }

    // Authorization/bookkeeping only: the match host decides the game action.
    // An insufficient resource request cannot partially consume resources.
    [[nodiscard]] ItemUseResult use_selected(std::uint32_t amount=1U) noexcept {
        if (amount==0U) return ItemUseResult::InvalidAmount;
        if (!selected_) return ItemUseResult::NoSelection;
        auto& active=*slots_[*selected_];
        if (active.resource==ItemResource::Unlimited) return ItemUseResult::Used;
        if (amount>active.loaded) return ItemUseResult::InsufficientResource;
        active.loaded-=amount;
        return ItemUseResult::Used;
    }

    // Supply pickup is bounded by that item's reserve capacity. Returns
    // actual accepted units. Reserves are per item, not a shared ammo pool.
    [[nodiscard]] std::uint32_t add_reserve(
        std::size_t slot,std::uint32_t amount) noexcept {
        if (slot>=slots_.size() || !slots_[slot] ||
            slots_[slot]->resource!=ItemResource::Limited) return 0U;
        auto& item_value=*slots_[slot];
        const auto accepted=(std::min)(amount,item_value.reserve_capacity-item_value.reserve);
        item_value.reserve+=accepted;
        return accepted;
    }

    // Atomic transfer of abstract resource counts. Call after any game-defined
    // reload animation/time completes. No animation, timing or firing logic here.
    [[nodiscard]] std::uint32_t replenish_selected() noexcept {
        if (!selected_) return 0U;
        auto& active=*slots_[*selected_];
        if (active.resource!=ItemResource::Limited) return 0U;
        const auto moved=(std::min)(active.reserve,active.loaded_capacity-active.loaded);
        active.loaded+=moved;
        active.reserve-=moved;
        return moved;
    }
};

} // namespace mtb::fps
