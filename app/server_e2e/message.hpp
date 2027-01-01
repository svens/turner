#pragma once

/**
 * \file app/server_e2e/message.hpp
 * Messages that cases build themselves
 */

#include <app/server_e2e/check.hpp>
#include <turner/stun.hpp>
#include <turner/writer.hpp>
#include <pal/crypto/random.hpp>
#include <array>
#include <cstddef>
#include <utility>
#include <vector>

namespace turner::app_server_e2e
{

/// Message of \a Protocol to send
template <typename Protocol>
struct message
{
	/// Transaction ID
	typename Protocol::transaction_id id;

	/// Encoded message
	std::vector<std::byte> bytes;
};

/// Return random transaction ID of \a Protocol
template <typename Protocol>
[[nodiscard]] typename Protocol::transaction_id make_transaction_id ()
{
	return value_of(pal::crypto::random<typename Protocol::transaction_id>());
}

/// Return message of \a Protocol with random transaction ID, \a content and each \a attribute with zeros of its
/// maximum size as value
template <typename Protocol, typename Content, typename... Attribute>
[[nodiscard]] message<Protocol> make_message (const Content &content, Attribute... attribute)
{
	const auto id = make_transaction_id<Protocol>();
	std::array<std::byte, 1024> buffer{};
	message_writer<Protocol> writer{buffer, id, content};
	(writer.write(attribute, std::array<std::byte, Attribute::value_type::max_size>{}), ...);
	const auto bytes = value_of(std::move(writer).finish());
	return {.id = id, .bytes = {bytes.begin(), bytes.end()}};
}

/// Return Binding request larger than turner-server accepts
[[nodiscard]] inline message<stun> make_oversized_request ()
{
	auto request = make_message<stun>(stun::binding::request{});
	request.bytes[2] = std::byte{0x10};
	request.bytes.resize(request.bytes.size() + 0x1000);
	return request;
}

} // namespace turner::app_server_e2e
