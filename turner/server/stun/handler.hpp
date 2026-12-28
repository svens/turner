#pragma once

/**
 * \file turner/server/stun/handler.hpp
 * STUN and TURN message handling
 */

#include <turner/server/stun/binding.hpp>
#include <turner/server/dispatch.hpp>
#include <turner/server/event.hpp>
#include <turner/server/input_context.hpp>
#include <turner/server/server_context.hpp>
#include <turner/dispatcher.hpp>
#include <turner/error.hpp>
#include <turner/reader.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <turner/value.hpp>
#include <cstddef>

namespace turner::server
{

/// Handler of sessions sniffed as session_protocol::stun
template <typename Host, typename StaticConfig>
class stun_handler
{
public:

	/// Type of state shared with the server
	using server_context_type = server_context<Host, StaticConfig>;

	/// Time point of StaticConfig::clock_type
	using time_point = typename server_context_type::time_point;

	/// Construct handler using state of \a server
	explicit stun_handler (server_context_type &server) noexcept;

	/// Handle datagram \a input at \a now
	[[nodiscard]] auto on_datagram (const time_point &now, const service_datagram &input) noexcept
		-> service_datagram::result;

	/// Handle stream bytes \a input at \a now
	[[nodiscard]] auto on_stream_data (const time_point &now, const service_stream_data &input) noexcept
		-> service_stream_data::result;

private:

	server_context_type &server_;

	using context_type = input_context<Host, StaticConfig>;

	template <typename Event>
	auto on_message (const context_type &context, const message_reader<turn> &message) noexcept
		-> decltype(Event::result::action);

	template <typename Event, auto Method>
	static auto handle (const context_type &context) noexcept;
};

template <typename Host, typename StaticConfig>
stun_handler<Host, StaticConfig>::stun_handler (server_context_type &server) noexcept
	: server_{server}
{
}

template <typename Host, typename StaticConfig>
auto stun_handler<Host, StaticConfig>::on_datagram (const time_point &now, const service_datagram &input) noexcept
	-> service_datagram::result
{
	const auto offset = static_cast<std::size_t>(input.payload.data() - input.buffer.data());
	const auto buffer = input.buffer.subspan(offset);
	const auto message = turn::parse(buffer, input.payload.size());
	if (!message || message->size() != input.payload.size())
	{
		return {.action = ignore{}};
	}
	const transport_address remote{input.remote};
	const context_type context
	{
		.server = server_,
		.now = now,
		.remote = remote,
		.response = buffer,
	};
	return {.action = on_message<service_datagram>(context, *message)};
}

template <typename Host, typename StaticConfig>
auto stun_handler<Host, StaticConfig>::on_stream_data (
	const time_point &now,
	const service_stream_data &input) noexcept
	-> service_stream_data::result
{
	const auto message = turn::parse(input.received, input.received.size());
	if (message)
	{
		const context_type context
		{
			.server = server_,
			.now = now,
			.remote = server_.client_channels[input.channel].remote,
			.response = input.response,
			.channel = input.channel,
		};
		return
		{
			.action = on_message<service_stream_data>(context, *message),
			.size = service_stream_data::consumed{message->size()},
		};
	}
	if (message.error() == errc::incomplete)
	{
		return
		{
			.action = ignore{},
			.size = service_stream_data::need_more{.total_size = input.received.size() + 1},
		};
	}
	server_.client_channels.release(input.channel);
	return {.action = close{}};
}

template <typename Host, typename StaticConfig>
template <typename Event>
auto stun_handler<Host, StaticConfig>::on_message (
	const context_type &context,
	const message_reader<turn> &message) noexcept
	-> decltype(Event::result::action)
{
	return message_dispatcher<turn>{}
		.on<stun::binding::request>(handle<Event, on_binding<Host, StaticConfig>>(context))
		.template on<stun::binding::indication>(handle<Event, on_binding_indication<Host, StaticConfig>>(context))
		.on_unhandled_request(ignore_unhandled<Event>)
		.on_unhandled_other(ignore_unhandled<Event>)
		.dispatch(message)
	;
}

template <typename Host, typename StaticConfig>
template <typename Event, auto Method>
auto stun_handler<Host, StaticConfig>::handle (const context_type &context) noexcept
{
	return handle_with<Event, Method, stun::credentials>(context);
}

} // namespace turner::server
