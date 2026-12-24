#pragma once

/**
 * \file turner/simple_client/simple_client.hpp
 * Request/response STUN/TURN client
 */

#include <turner/attribute.hpp>
#include <turner/error.hpp>
#include <turner/protocol_error.hpp>
#include <turner/reader.hpp>
#include <turner/stun.hpp>
#include <turner/writer.hpp>
#include <pal/result.hpp>
#include <cstddef>
#include <span>

namespace turner::simple_client
{

/// Write Binding request with transaction \a id into \a buffer and return it. Fails with errc::buffer_too_small if it
/// does not fit.
/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-6.1
[[nodiscard]] inline pal::result<std::span<const std::byte>> make_binding_request (
	std::span<std::byte> buffer,
	const stun::transaction_id &id) noexcept
{
	return message_writer<stun>{buffer, id, stun::binding::request{}}.finish();
}

/// Return content of Binding success response to the request with transaction \a id, read from first \a received bytes
/// of \a buffer. Fails with:
/// - errors of stun::parse() and message_reader::read()
/// - errc::transaction_id_mismatch if the message is of another transaction
/// - errc::unexpected_message_type if the message is not a Binding response
/// - errc::unknown_attribute if success response has an unknown comprehension-required attribute
/// - protocol_errc of ERROR-CODE if the message is Binding error response
/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-6.3.3
[[nodiscard]] inline pal::result<stun::binding::success> parse_binding_response (
	std::span<std::byte> buffer,
	std::size_t received,
	const stun::transaction_id &id) noexcept
{
	const auto message = stun::parse(buffer, received);
	if (!message)
	{
		return pal::unexpected{message.error()};
	}
	if (message->transaction_id() != id)
	{
		return make_unexpected(errc::transaction_id_mismatch);
	}

	switch (message->type())
	{
		case stun::binding::success::type:
			if (message->unknown(attributes<stun::xor_mapped_address, stun::mapped_address>))
			{
				return make_unexpected(errc::unknown_attribute);
			}
			return message->read<stun::binding::success>();

		case stun::binding::failure::type:
		{
			const auto failure = message->read<stun::binding::failure>();
			return pal::unexpected{failure ? make_error_code(failure->error_code->code) : failure.error()};
		}

		default:
			return make_unexpected(errc::unexpected_message_type);
	}
}

} // namespace turner::simple_client
