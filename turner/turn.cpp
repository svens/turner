#include <turner/turn.hpp>
#include <turner/__wire.hpp>
#include <turner/error.hpp>
#include <turner/reader.hpp>
#include <turner/session.hpp>
#include <turner/stun.hpp>
#include <turner/value.hpp>
#include <turner/writer.hpp>
#include <pal/result.hpp>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace turner
{

namespace
{

using __wire::attribute_header_size;

constexpr uint8_t first_channel_first_byte = turn::channel_number_value::first >> 8;
constexpr uint8_t last_channel_first_byte = turn::channel_number_value::last >> 8;

constexpr uint16_t data_indication_type = turn::message_type(0x007, message_class::indication);

} // namespace

pal::result<message_reader<turn>> turn::parse (std::span<std::byte> buffer, size_t received) noexcept
{
	return __stun::parse(buffer, received).transform([&](uint16_t attributes_end) noexcept
	{
		return message_reader<turn>{buffer, attributes_end};
	});
}

session_content turn::peek (std::span<const std::byte> bytes) noexcept
{
	if (bytes.empty())
	{
		return session_content::need_more;
	}

	const auto first = std::to_integer<uint8_t>(bytes.front());
	if (first <= __wire::stun_first_byte_max)
	{
		return session_content::message;
	}
	if (first_channel_first_byte <= first && first <= last_channel_first_byte)
	{
		return session_content::data;
	}
	return session_content::other;
}

pal::result<turn::channel_data> turn::parse_channel_data (
	std::span<const std::byte> buffer,
	size_t received,
	turner::transport transport) noexcept
{
	if (received < attribute_header_size)
	{
		return make_unexpected(errc::incomplete);
	}

	const auto &header = __wire::type_and_length::read(buffer);
	const uint16_t channel = header.type;
	if (channel < channel_number_value::first || channel > channel_number_value::last)
	{
		return make_unexpected(errc::unexpected_message_type);
	}

	const size_t length = header.length;
	const auto unpadded_size = attribute_header_size + length;
	const auto padded_size = __wire::align_up(unpadded_size, attribute_alignment);
	const auto required_size = transport == turner::transport::stream ? padded_size : unpadded_size;
	if (required_size > received)
	{
		return make_unexpected(errc::incomplete);
	}

	return channel_data
	{
		channel,
		buffer.subspan(attribute_header_size, length),
		(std::min)(padded_size, received),
	};
}

std::span<const std::byte> turn::make_channel_data (
	std::span<std::byte> buffer,
	uint16_t channel,
	std::span<const std::byte> payload) noexcept
{
	const auto padding = __wire::padding(payload.size(), attribute_alignment);
	const auto frame = __wire::frame_around(buffer, payload, attribute_header_size, padding);
	__wire::type_and_length::write(frame, channel, payload.size());
	std::ranges::fill(frame.last(padding), std::byte{});
	return frame;
}

std::span<const std::byte> turn::make_data_indication (
	std::span<std::byte> buffer,
	const transaction_id &id,
	const transport_address &peer,
	std::span<const std::byte> payload) noexcept
{
	return __writer::make_data_indication<turn, decltype(xor_peer_address), decltype(data)>(
		buffer,
		data_indication_type,
		id,
		peer,
		payload
	);
}

} // namespace turner
