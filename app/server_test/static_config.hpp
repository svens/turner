#pragma once

/**
 * \file app/server_test/static_config.hpp
 * Fake clock and server configuration using it
 */

#include <turner/server/static_config.hpp>
#include <chrono>

namespace turner::server_test
{

/// Clock types without now(): time enters the server only from the host
struct clock
{
	/// Duration type
	using duration = std::chrono::nanoseconds;

	/// Arithmetic type of duration
	using rep = duration::rep;

	/// Tick period of duration
	using period = duration::period;

	/// Time point type
	using time_point = std::chrono::time_point<clock, duration>;
};

/// Server configuration with the fake clock
struct static_config: server::static_config
{
	/// Fake clock
	using clock_type = clock;
};

} // namespace turner::server_test
