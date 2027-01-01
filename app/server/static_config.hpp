#pragma once

/**
 * \file app/server/static_config.hpp
 * Compile-time configuration of turner-server
 */

#include <turner/server/static_config.hpp>
#include <chrono>
#include <cstddef>

namespace turner::app_server
{

using namespace std::chrono_literals;

/// Compile-time configuration of turner-server
struct static_config: server::static_config
{
	// TODO(svens): placeholders until the server provides buffer constants over all protocols

	/// Largest datagram received: UDP payload of a 1500-byte IPv4 packet. A larger one is dropped.
	///
	/// With datagram_offset and the task in front of it, a slot of the task pool takes 1792 bytes: whole cache
	/// lines, but not a power of two. Slots 2048 bytes apart make tasks compete for the same few sets of the L1
	/// cache.
	static constexpr std::size_t max_datagram_size = 1472;

	/// Room in front of a received datagram for a relay header
	static constexpr std::size_t datagram_offset = 64;

	/// Size of the receive buffer and of the send buffer of a connection
	static constexpr std::size_t stream_buffer_size = 2048;

	/// Datagrams received or replied to at once, per listener
	static constexpr std::size_t datagram_tasks = 1024;

	/// Wait before accepting again after a failure
	static constexpr std::chrono::milliseconds accept_retry_delay = 100ms;

	/// How often a host checks if it is to stop
	static constexpr std::chrono::seconds stop_check_interval = 1s;

	/// Descriptors for everything but connections: listeners, event loop, standard streams
	static constexpr std::size_t spare_descriptors = 1024;
};

} // namespace turner::app_server
