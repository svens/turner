#pragma once

/**
 * \file turner/server/dispatch.hpp
 * Callables protocol handlers register with message_dispatcher, and responses of their methods
 */

#include <turner/server/event.hpp>
#include <turner/server/observe.hpp>
#include <turner/dispatcher.hpp>
#include <turner/method.hpp>
#include <turner/protocol_error.hpp>
#include <turner/writer.hpp>
#include <concepts>
#include <system_error>
#include <type_traits>
#include <utility>

namespace turner::server
{

/// Return writer of response \a content to \a message, observed by the host. \a message is invalid after the call.
template <typename Context, typename Protocol, typename Message, typename Content>
	requires std::same_as<Content, typename received<Protocol, Message>::method_type::success>
		|| std::same_as<Content, typename received<Protocol, Message>::method_type::failure>
[[nodiscard]] message_writer<Protocol> respond (
	const Context &context,
	received<Protocol, Message> &&message,
	const Content &content) noexcept
{
	context.server.host.observe(response<Content>
	{
		.message = content,
		.transaction_id = message.reader().transaction_id(),
		.channel = context.channel,
	});
	if constexpr (std::same_as<Content, typename received<Protocol, Message>::method_type::success>)
	{
		return std::move(message).to_success(context.response, content);
	}
	else
	{
		return std::move(message).to_failure(context.response, content);
	}
}

/// Return callable that handles message of \a Event with \a Method. \a Extras are contents whose attributes the message
/// may have in addition to its own. The callable refers to \a context.
template <typename Event, auto Method, typename... Extras, typename Context>
auto handle_with (const Context &context) noexcept
{
	return [&context](auto &&message) noexcept -> decltype(Event::result::action)
	{
		using received_type = std::remove_cvref_t<decltype(message)>;
		using message_type = typename received_type::message_type;
		using protocol_type = typename received_type::protocol_type;
		constexpr bool is_request = __message_content::request_content<message_type>;

		if constexpr (is_request)
		{
			context.server.host.observe(request<message_type>
			{
				.message = *message,
				.transaction_id = message.reader().transaction_id(),
				.channel = context.channel,
			});
		}

		const auto unknown = message.reader().template unknown<message_type, Extras...>();
		if (unknown)
		{
			if constexpr (is_request)
			{
				using failure_type = typename received_type::method_type::failure;
				const failure_type failure{.error_code = protocol_errc::unknown_attribute};
				const auto written = respond(context, std::forward<decltype(message)>(message), failure)
					.write(protocol_type::unknown_attributes, unknown)
					.finish()
				;
				return reply{.data = *written};
			}
			else
			{
				return ignore{};
			}
		}
		return Method(context, std::forward<decltype(message)>(message));
	};
}

/// Ignore message no other callable handled
template <typename Event>
inline constexpr auto ignore_unhandled = [](const auto &, const std::error_code &) noexcept
	-> decltype(Event::result::action)
{
	return ignore{};
};

} // namespace turner::server
