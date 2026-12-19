#pragma once

/**
 * \file turner/server/server.hpp
 * TURN server
 */

#include <turner/server/event.hpp>
#include <turner/server/host.hpp>
#include <turner/server/id.hpp>
#include <turner/server/session.hpp>
#include <turner/server/slot_table.hpp>
#include <turner/server/static_config.hpp>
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

	Host &host_;
	slot_table<client_channel_tag, session, StaticConfig::max_client_channels> client_channels_;

	void close (client_channel_id channel) noexcept;

	auto on_stun_datagram (const time_point &now, const service_datagram &input) noexcept
		-> service_datagram::result;

	auto on_msturn_datagram (const time_point &now, const service_datagram &input) noexcept
		-> service_datagram::result;

	auto on_stun_stream_data (const time_point &now, const service_stream_data &input) noexcept
		-> service_stream_data::result;

	auto on_msturn_stream_data (const time_point &now, const service_stream_data &input) noexcept
		-> service_stream_data::result;
};

template <typename Host, typename StaticConfig>
server<Host, StaticConfig>::server (Host &host) noexcept
	: host_{host}
{
	static_assert(turner::server::host<Host>);
}

template <typename Host, typename StaticConfig>
auto server<Host, StaticConfig>::on (const time_point &now, const service_datagram &input) noexcept
	-> service_datagram::result
{
	switch (sniff(input.payload, transport::datagram))
	{
		case session_protocol::stun:
			return on_stun_datagram(now, input);

		case session_protocol::msturn:
			return on_msturn_datagram(now, input);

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
	std::ignore = input;
	const auto channel = client_channels_.acquire();
	if (!channel)
	{
		return {.action = service_stream_opened::refuse{}};
	}
	client_channels_[*channel].protocol = session_protocol::need_more;
	return {.action = service_stream_opened::accept{.channel = *channel}};
}

template <typename Host, typename StaticConfig>
auto server<Host, StaticConfig>::on (const time_point &now, const service_stream_data &input) noexcept
	-> service_stream_data::result
{
	auto &session = client_channels_[input.channel];
	if (session.protocol == session_protocol::need_more)
	{
		session.protocol = sniff(input.received, transport::stream);
	}

	switch (session.protocol)
	{
		case session_protocol::stun:
			return on_stun_stream_data(now, input);

		case session_protocol::msturn:
			return on_msturn_stream_data(now, input);

		case session_protocol::need_more:
			return
			{
				.action = ignore{},
				.size = service_stream_data::need_more{.total_size = input.received.size() + 1},
			};

		case session_protocol::other:
			break;
	}
	close(input.channel);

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
	client_channels_.release(input.channel);
}

template <typename Host, typename StaticConfig>
void server<Host, StaticConfig>::close (client_channel_id channel) noexcept
{
	host_.hook(client_channel_close{.channel = channel});
	client_channels_.release(channel);
}

template <typename Host, typename StaticConfig>
auto server<Host, StaticConfig>::on_stun_datagram (const time_point &now, const service_datagram &input) noexcept
	-> service_datagram::result
{
	std::ignore = now;
	std::ignore = input;
	return {.action = ignore{}};
}

template <typename Host, typename StaticConfig>
auto server<Host, StaticConfig>::on_msturn_datagram (const time_point &now, const service_datagram &input) noexcept
	-> service_datagram::result
{
	std::ignore = now;
	std::ignore = input;
	return {.action = ignore{}};
}

template <typename Host, typename StaticConfig>
auto server<Host, StaticConfig>::on_stun_stream_data (const time_point &now, const service_stream_data &input) noexcept
	-> service_stream_data::result
{
	std::ignore = now;
	return
	{
		.action = ignore{},
		.size = service_stream_data::consumed{input.received.size()},
	};
}

template <typename Host, typename StaticConfig>
auto server<Host, StaticConfig>::on_msturn_stream_data (
	const time_point &now,
	const service_stream_data &input) noexcept
	-> service_stream_data::result
{
	std::ignore = now;
	return
	{
		.action = ignore{},
		.size = service_stream_data::consumed{input.received.size()},
	};
}

} // namespace turner::server
