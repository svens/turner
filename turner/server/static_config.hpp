#pragma once

/**
 * \file turner/server/static_config.hpp
 * Server compile-time configuration
 */

#include <chrono>
#include <cstdint>

namespace turner::server
{

/// Clock type of static_config: a type with the member types of \c std::chrono clocks
template <typename T>
concept clock = requires
{
	typename T::rep;
	typename T::period;
	typename T::duration;
	typename T::time_point;
};

/// Compile-time configuration of the server. A deployment derives from it and hides the members it changes.
struct static_config
{
	/// Clock of the time points passed to the server; the server never calls its \c now()
	using clock_type = std::chrono::steady_clock;

	/// Most client channels open at once: streams and datagram sessions of all address families together
	static constexpr uint16_t max_client_channels = 10'000;
};

} // namespace turner::server
