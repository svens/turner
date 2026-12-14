#pragma once

/**
 * \file turner/server/static_config.hpp
 * Server compile-time configuration
 */

#include <chrono>

namespace turner::server
{

/// Compile-time configuration of the server. A deployment derives from it and hides the members it changes.
struct static_config
{
	/// Clock of the time points passed to the server; the server never calls its \c now()
	using clock_type = std::chrono::steady_clock;
};

} // namespace turner::server
