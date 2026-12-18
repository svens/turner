#pragma once

/**
 * \file turner/server/session.hpp
 * Per client channel state
 */

#include <turner/session.hpp>

namespace turner::server
{

/// State of a client channel
struct session
{
	/// Protocol of the session; session_protocol::need_more until its first bytes tell
	session_protocol protocol;
};

} // namespace turner::server
