#pragma once

/**
 * \file turner/server/server_context.hpp
 * State shared by the server and its protocol handlers
 */

#include <turner/server/host.hpp>
#include <turner/server/id.hpp>
#include <turner/server/session.hpp>
#include <turner/server/slot_table.hpp>

namespace turner::server
{

/// State owned by the server and referenced by its protocol handlers
template <typename Host, typename StaticConfig>
struct server_context
{
	/// Time point of StaticConfig::clock_type
	using time_point = typename StaticConfig::clock_type::time_point;

	/// Host whose hooks are called
	Host &host;

	/// Open client channels
	slot_table<client_channel_tag, session, StaticConfig::max_client_channels> client_channels;

	/// Construct with no open client channels
	explicit server_context (Host &host) noexcept;

	/// Close \a channel on the host and release it
	void close (client_channel_id channel) noexcept;
};

template <typename Host, typename StaticConfig>
server_context<Host, StaticConfig>::server_context (Host &host) noexcept
	: host{host}
{
}

template <typename Host, typename StaticConfig>
void server_context<Host, StaticConfig>::close (client_channel_id channel) noexcept
{
	host.hook(client_channel_close{.channel = channel});
	client_channels.release(channel);
}

} // namespace turner::server
