#pragma once

/**
 * \file turner/server/server.hpp
 * TURN server
 */

#include <turner/server/event.hpp>
#include <turner/server/host.hpp>
#include <turner/server/msturn/handler.hpp>
#include <turner/server/protocol_handler.hpp>
#include <turner/server/server_context.hpp>
#include <turner/server/static_config.hpp>
#include <turner/server/stun/handler.hpp>
#include <turner/session.hpp>
#include <tuple>

namespace turner::server
{

/// Server state machine without I/O
/// \tparam Host Pushes inputs
/// \tparam StaticConfig Compile-time configuration
template <typename Host, typename StaticConfig = static_config>
class server
{
	static_assert(clock<typename StaticConfig::clock_type>);

public:

	/// Time point of StaticConfig::clock_type
	using time_point = typename StaticConfig::clock_type::time_point;

	/// Duration of StaticConfig::clock_type
	using duration = typename StaticConfig::clock_type::duration;

	/// Construct server calling hooks of \a host
	explicit server (Host &host) noexcept;

	server (const server &) = delete;
	server &operator= (const server &) = delete;
	server (server &&) = delete;
	server &operator= (server &&) = delete;

	/// Handle \a input received on a service socket at \a now
	[[nodiscard]] auto on (const time_point &now, const service_datagram &input) noexcept
		-> service_datagram::result;

	/// Open client channel for stream \a input at \a now
	[[nodiscard]] auto on (const time_point &now, const service_stream_opened &input) noexcept
		-> service_stream_opened::result;

	/// Handle bytes \a input received on an opened stream at \a now
	[[nodiscard]] auto on (const time_point &now, const service_stream_data &input) noexcept
		-> service_stream_data::result;

	/// Close client channel of stream \a input closed by the client at \a now
	void on (const time_point &now, const service_stream_closed &input) noexcept;

private:

	server_context<Host, StaticConfig> context_;
	stun_handler<Host, StaticConfig> stun_;
	msturn_handler<Host, StaticConfig> msturn_;
};

template <typename Host, typename StaticConfig>
server<Host, StaticConfig>::server (Host &host) noexcept
	: context_{host}
	, stun_{context_}
	, msturn_{context_}
{
	static_assert(turner::server::host<Host>);
	static_assert(protocol_handler<stun_handler<Host, StaticConfig>, time_point>);
	static_assert(protocol_handler<msturn_handler<Host, StaticConfig>, time_point>);
}

template <typename Host, typename StaticConfig>
auto server<Host, StaticConfig>::on (const time_point &now, const service_datagram &input) noexcept
	-> service_datagram::result
{
	switch (sniff(input.payload, transport::datagram))
	{
		case session_protocol::stun:
			return stun_.on_datagram(now, input);

		case session_protocol::msturn:
			return msturn_.on_datagram(now, input);

		case session_protocol::need_more:
		case session_protocol::other:
			break;
	}
	return {.action = ignore{}};
}

template <typename Host, typename StaticConfig>
auto server<Host, StaticConfig>::on (const time_point &now, const service_stream_opened &input) noexcept
	-> service_stream_opened::result
{
	std::ignore = now;
	const auto channel = context_.client_channels.acquire(
	{
		.protocol = session_protocol::need_more,
		.remote = input.remote,
	});
	if (!channel)
	{
		return {.action = service_stream_opened::refuse{}};
	}
	return {.action = service_stream_opened::accept{.channel = *channel}};
}

template <typename Host, typename StaticConfig>
auto server<Host, StaticConfig>::on (const time_point &now, const service_stream_data &input) noexcept
	-> service_stream_data::result
{
	auto &session = context_.client_channels[input.channel];
	if (session.protocol == session_protocol::need_more)
	{
		session.protocol = sniff(input.received, transport::stream);
	}

	switch (session.protocol)
	{
		case session_protocol::stun:
			return stun_.on_stream_data(now, input);

		case session_protocol::msturn:
			return msturn_.on_stream_data(now, input);

		case session_protocol::need_more:
			return
			{
				.action = ignore{},
				.size = service_stream_data::need_more{.total_size = input.received.size() + 1},
			};

		case session_protocol::other:
			break;
	}
	context_.close(input.channel);

	return
	{
		.action = ignore{},
		.size = service_stream_data::consumed{input.received.size()},
	};
}

template <typename Host, typename StaticConfig>
void server<Host, StaticConfig>::on (const time_point &now, const service_stream_closed &input) noexcept
{
	std::ignore = now;
	context_.client_channels.release(input.channel);
}

} // namespace turner::server
