#pragma once

/**
 * \file turner/server/server_context.hpp
 * State shared by the server and its protocol handlers
 */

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
};

template <typename Host, typename StaticConfig>
server_context<Host, StaticConfig>::server_context (Host &host) noexcept
	: host{host}
{
}

} // namespace turner::server
