#pragma once

/**
 * \file turner/server/msturn/handler.hpp
 * MS-TURN message handling
 */

#include <turner/server/event.hpp>
#include <turner/server/server_context.hpp>
#include <tuple>

namespace turner::server
{

/// Handler of sessions sniffed as session_protocol::msturn
template <typename Host, typename StaticConfig>
class msturn_handler
{
public:

	/// Type of state shared with the server
	using server_context_type = server_context<Host, StaticConfig>;

	/// Time point of StaticConfig::clock_type
	using time_point = typename server_context_type::time_point;

	/// Construct handler using state of \a server
	explicit msturn_handler (server_context_type &server) noexcept;

	/// Handle datagram \a input at \a now
	[[nodiscard]] auto on_datagram (const time_point &now, const service_datagram &input) noexcept
		-> service_datagram::result;

	/// Handle stream bytes \a input at \a now
	[[nodiscard]] auto on_stream_data (const time_point &now, const service_stream_data &input) noexcept
		-> service_stream_data::result;

private:

	server_context_type &server_;
};

template <typename Host, typename StaticConfig>
msturn_handler<Host, StaticConfig>::msturn_handler (server_context_type &server) noexcept
	: server_{server}
{
}

template <typename Host, typename StaticConfig>
auto msturn_handler<Host, StaticConfig>::on_datagram (const time_point &now, const service_datagram &input) noexcept
	-> service_datagram::result
{
	std::ignore = now;
	std::ignore = input;
	return {.action = ignore{}};
}

template <typename Host, typename StaticConfig>
auto msturn_handler<Host, StaticConfig>::on_stream_data (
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
