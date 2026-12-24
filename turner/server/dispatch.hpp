#pragma once

/**
 * \file turner/server/dispatch.hpp
 * Callables protocol handlers register with message_dispatcher
 */

#include <turner/server/event.hpp>
#include <turner/protocol_error.hpp>
#include <concepts>
#include <system_error>
#include <type_traits>
#include <utility>

namespace turner::server
{

/// Return callable that checks its message for unknown comprehension-required attributes, then passes it to
/// \a Method with \a context and returns the result as action of \a Event. Attributes are known if they are fields of
/// the registered message content or of \a Extras. Message with unknown ones does not reach \a Method: a request is
/// answered with error 420 listing them, written into the response buffer of \a context, and anything else is
/// ignored. The callable refers to \a context.
template <typename Event, auto Method, typename... Extras, typename Context>
auto handle_with (const Context &context) noexcept
{
	return [&context](auto &&message) noexcept -> decltype(Event::result::action)
	{
		using received_type = std::remove_cvref_t<decltype(message)>;
		using message_type = typename received_type::message_type;
		using protocol_type = typename received_type::protocol_type;

		const auto unknown = message.reader().template unknown<message_type, Extras...>();
		if (unknown)
		{
			using request_type = typename received_type::method_type::request_type;
			if constexpr (std::derived_from<message_type, request_type>)
			{
				const auto written = std::forward<decltype(message)>(message)
					.to_failure(context.response, {.error_code = protocol_errc::unknown_attribute})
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
