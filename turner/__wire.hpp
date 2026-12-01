#pragma once

/**
 * \file turner/__wire.hpp
 * Wire layout pieces common to all protocols
 * \internal
 */

#include <pal/packed_struct.hpp>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace turner::__wire
{

struct type_and_length
{
	pal::big_endian<uint16_t> type;
	pal::big_endian<uint16_t> length;

	static const type_and_length &read (std::span<const std::byte> bytes) noexcept
	{
		return pal::packed_as<type_and_length>(bytes.first<sizeof(type_and_length)>());
	}

	static void write (std::span<std::byte> bytes, uint16_t type, size_t length) noexcept
	{
		pal::packed_as<type_and_length>(bytes.first<sizeof(type_and_length)>()) =
		{
			.type = type,
			.length = static_cast<uint16_t>(length),
		};
	}
};

static_assert(pal::packed_struct<type_and_length>);

inline constexpr size_t attribute_header_size = sizeof(type_and_length);

inline constexpr uint16_t type_reserved_bits = 0b1100'0000'0000'0000;

inline constexpr uint8_t stun_first_byte_max = 3;

constexpr bool comprehension_required (uint16_t attribute_type) noexcept
{
	return attribute_type < 0x8000;
}

constexpr size_t align_up (size_t size, size_t alignment) noexcept
{
	return (size + alignment - 1) & ~(alignment - 1);
}

constexpr size_t padding (size_t size, size_t alignment) noexcept
{
	return align_up(size, alignment) - size;
}

inline std::span<std::byte> frame_around (
	std::span<std::byte> buffer,
	std::span<const std::byte> payload,
	size_t headroom,
	size_t tailroom) noexcept
{
	const auto offset = static_cast<size_t>(payload.data() - buffer.data());
	return buffer.subspan(offset - headroom, headroom + payload.size() + tailroom);
}

inline bool matches_at (
	std::span<const std::byte> bytes,
	size_t offset,
	std::span<const std::byte> expected) noexcept
{
	if (bytes.size() <= offset)
	{
		return true;
	}
	const auto present = bytes.subspan(offset);
	const auto size = (std::min)(present.size(), expected.size());
	return std::ranges::equal(present.first(size), expected.first(size));
}

template <uint8_t... Byte>
inline constexpr std::array<std::byte, sizeof...(Byte)> bytes{std::byte{Byte}...};

template <typename Protocol>
constexpr size_t attributes_offset = (std::max)(
	Protocol::header_size,
	Protocol::cookie_offset + Protocol::cookie.size()
);

} // namespace turner::__wire
