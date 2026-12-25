#pragma once

/**
 * \file turner/simple_client/simple_client.hpp
 * Request/response STUN client
 */

#include <turner/error.hpp>
#include <turner/method.hpp>
#include <turner/protocol_error.hpp>
#include <turner/reader.hpp>
#include <turner/stun.hpp>
#include <turner/writer.hpp>
#include <pal/result.hpp>
#include <concepts>
#include <cstddef>
#include <span>

namespace turner::simple_client
{

/// Writes requests and indications, and reads responses of \a Protocol. It does no I/O, has no timers and does not know
/// which requests are in flight: caller chooses transaction IDs and matches received messages to them.
template <std::same_as<stun> Protocol>
class simple_client
{
public:

	/// Protocol of the client
	using protocol_type = Protocol;

	/// Transaction ID
	using transaction_id = typename Protocol::transaction_id;

	/// Write request or indication \a content with transaction \a id into \a buffer and return it, or first failure of
	/// message_writer. Values of \a content must not refer to bytes of the buffer.
	template <message_content Message>
		requires __message_content::usable<Message, Protocol>
			&& (__message_content::request_content<Message> || __message_content::indication_content<Message>)
	[[nodiscard]] pal::result<std::span<const std::byte>> make (
		const transaction_id &id,
		std::span<std::byte> buffer,
		const Message &content) const noexcept
	{
		return message_writer<Protocol>{buffer, id, content}.finish();
	}

	/// Return success response \a Message to request with transaction \a id, read from \a bytes, which must hold
	/// one whole message and are not modified. Fails with:
	/// - errors of stun::parse() and message_reader::read()
	/// - errc::unexpected_message_length if more bytes follow the message
	/// - errc::transaction_id_mismatch if the message is of another transaction
	/// - errc::unexpected_message_type if the message is not a response of the method
	/// - errc::unknown_attribute if success response has an unknown comprehension-required attribute
	/// - \ref protocol_errc of ERROR-CODE if the message is error response. Read its other attributes from
	///   \a bytes with stun::parse().
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-6.3.3
	template <message_content Message>
		requires __message_content::usable<Message, Protocol> && __message_content::success_content<Message>
	[[nodiscard]] pal::result<Message> expect (
		const transaction_id &id,
		std::span<std::byte> bytes) const noexcept
	{
		const auto message = Protocol::parse(bytes, bytes.size());
		if (!message)
		{
			return pal::unexpected{message.error()};
		}
		if (message->size() != bytes.size())
		{
			return make_unexpected(errc::unexpected_message_length);
		}
		if (message->transaction_id() != id)
		{
			return make_unexpected(errc::transaction_id_mismatch);
		}
		if (message->type() == Message::method_type::failure_type::type)
		{
			const auto error = message->read(Protocol::error_code);
			return pal::unexpected{error ? make_error_code(error->code) : error.error()};
		}
		if (message->type() != Message::type)
		{
			return make_unexpected(errc::unexpected_message_type);
		}
		if (message->template unknown<Message>())
		{
			return make_unexpected(errc::unknown_attribute);
		}
		return message->template read<Message>();
	}
};

} // namespace turner::simple_client
