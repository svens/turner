#pragma once

/**
 * \file turner/server/host.hpp
 * Hooks the server calls on its host
 */

#include <turner/server/id.hpp>

namespace turner::server
{

/// Hook request: close client channel; for a stream, the host closes the connection
struct client_channel_close
{
	/// Client channel to close
	client_channel_id channel;
};

/// Host of the server: provides the hooks the server calls
template <typename T>
concept host = requires (T &host, const client_channel_close &client_channel_close)
{
	{ host.hook(client_channel_close) } noexcept;
};

} // namespace turner::server
