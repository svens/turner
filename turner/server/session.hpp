#pragma once

/**
 * \file turner/server/session.hpp
 * Per client channel state
 */

#include <turner/session.hpp>
#include <turner/value.hpp>

namespace turner::server
{

/// State of a client channel
struct session
{
	/// Protocol of the session; session_protocol::need_more until its first bytes tell
	session_protocol protocol;

	/// Client's endpoint
	transport_address remote;
};

} // namespace turner::server
