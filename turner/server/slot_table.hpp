#pragma once

/**
 * \file turner/server/slot_table.hpp
 * Slot table issuing ids
 */

#include <turner/server/id.hpp>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <type_traits>

namespace turner::server
{

/// Table of up to \a Capacity values of type \a Value, each named by an id of the kind \a Tag
template <typename Tag, typename Value, uint16_t Capacity>
class slot_table
{
	static_assert(std::is_trivially_copyable_v<Value>);
	static_assert(Capacity > 0 && Capacity < UINT16_MAX);

public:

	/// Id naming a slot
	using id_type = basic_id<Tag>;

	/// Store \a value in a free slot and return its id, or nothing if the table is full
	[[nodiscard]] std::optional<id_type> acquire (const Value &value) noexcept
	{
		if (free_head_ != none)
		{
			const auto index = free_head_;
			auto &slot = slots_[index];
			free_head_ = slot.next_free;
			slot.generation = next_generation(slot.generation);
			std::construct_at(&slot.value, value);
			return id_type{{.index = index, .generation = slot.generation}};
		}
		if (high_water_ < Capacity)
		{
			const auto index = high_water_++;
			auto &slot = slots_[index];
			slot.generation = 1;
			std::construct_at(&slot.value, value);
			return id_type{{.index = index, .generation = 1}};
		}
		return std::nullopt;
	}

	/// Free slot of \a id
	void release (id_type id) noexcept
	{
		auto &slot = slots_[id.index()];
		slot.next_free = free_head_;
		free_head_ = id.index();
	}

	/// Return value in slot of \a id
	[[nodiscard]] Value &operator[] (id_type id) noexcept
	{
		return slots_[id.index()].value;
	}

private:

	static constexpr uint16_t none = Capacity;

	static constexpr uint16_t next_generation (uint16_t generation) noexcept
	{
		++generation;
		// LCOV_EXCL_START
		return generation == 0 ? 1 : generation;
		// LCOV_EXCL_STOP
	}

	struct slot
	{
		uint16_t generation;
		uint16_t next_free;
		union
		{
			Value value;
		};

		slot () noexcept
		{
		}
	};

	std::array<slot, Capacity> slots_;
	uint16_t high_water_ = 0;
	uint16_t free_head_ = none;
};

} // namespace turner::server
