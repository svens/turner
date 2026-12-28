#pragma once

/**
 * \file turner/server/input_context.hpp
 * State of the input being handled
 */

#include <turner/server/id.hpp>
#include <turner/server/server_context.hpp>
#include <turner/value.hpp>
#include <cstddef>
#include <span>

namespace turner::server
{

/// State of one input, passed to the functions handling its message
template <typename Host, typename StaticConfig>
struct input_context
{
	/// Time point of StaticConfig::clock_type
	using time_point = typename server_context<Host, StaticConfig>::time_point;

	/// State of the server
	server_context<Host, StaticConfig> &server;

	/// Time of the input
	time_point now;

	/// Client's endpoint
	const transport_address &remote;

	/// Buffer a response is written to; it may be the one holding the message
	std::span<std::byte> response;

	/// Client channel of the input's session, or default id if it has none
	client_channel_id channel{};
};

} // namespace turner::server
