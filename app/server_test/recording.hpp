#pragma once

/**
 * \file app/server_test/recording.hpp
 * Recordings of server results and observations
 */

#include <turner/field.hpp>
#include <turner/method.hpp>
#include <turner/protocol_error.hpp>
#include <turner/server/id.hpp>
#include <turner/stun.hpp>
#include <turner/value.hpp>
#include <pal/net/ip/udp.hpp>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace turner::app_server_test
{

/// Recorded results of input \a Event, oldest first
template <typename Event>
using recording = std::vector<typename Event::result>;

/// Recorded server::request or server::response
struct observation
{
	/// Client channel
	server::client_channel_id channel;

	/// Message as to_text() returns it
	std::string text;
};

/// Name of \a Method in to_text(). Specialized for each observed method.
template <typename Method>
struct method_name;

/// Name of STUN Binding
template <>
struct method_name<stun::binding>
{
	/// Name
	static constexpr std::string_view value = "stun::binding";
};

/// Return \a value as text
inline std::string to_text (const transport_address &value)
{
	return std::format("{}", pal::net::ip::udp::endpoint{value.address, value.port});
}

/// Return code of \a value as text
inline std::string to_text (const protocol_error &value)
{
	return std::format("{}", std::to_underlying(value.code));
}

/// Return \a bytes as hexadecimal text
inline std::string to_text (std::span<const std::byte> bytes)
{
	std::string text;
	for (const auto byte: bytes)
	{
		text += std::format("{:02x}", std::to_integer<unsigned>(byte));
	}
	return text;
}

/// Append \a field to \a text
template <auto Attribute>
void append_field (std::string &text, const required<Attribute> &field)
{
	text += std::format(";{:#06x}={}", field.attribute.type, to_text(*field));
}

/// Append \a field to \a text if it holds a value
template <auto Attribute>
void append_field (std::string &text, const optional<Attribute> &field)
{
	if (field)
	{
		text += std::format(";{:#06x}={}", field.attribute.type, to_text(*field));
	}
}

/// Return \a message as <tt>[method class]{txn=id;attribute type=value;...}</tt>
template <message_content Message>
std::string to_text (const Message &message, std::span<const std::byte> transaction_id)
{
	std::string_view message_class = "failure";
	if constexpr (__message_content::request_content<Message>)
	{
		message_class = "request";
	}
	else if constexpr (__message_content::success_content<Message>)
	{
		message_class = "success";
	}

	const auto name = method_name<typename Message::method_type>::value;
	auto text = std::format("[{} {}]{{txn={}", name, message_class, to_text(transaction_id));
	const auto fields = __message_content::apply_members<__message_content::field_count<Message>()>(
		message,
		[](const auto &...field) noexcept
		{
			return std::tie(field...);
		}
	);
	std::apply([&text](const auto &...field) { (append_field(text, field), ...); }, fields);
	text += '}';
	return text;
}

} // namespace turner::app_server_test
