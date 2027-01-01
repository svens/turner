#pragma once

/**
 * \file app/server_e2e/static_config.hpp
 * Driver compile-time configuration
 */

#include <chrono>
#include <cstddef>

namespace turner::app_server_e2e
{

using namespace std::chrono_literals;

/// Compile-time configuration of the driver
struct static_config
{
	/// Longest a case may wait for the server
	static constexpr std::chrono::seconds case_timeout = 10s;

	/// Same as case_timeout, for a long case
	static constexpr std::chrono::seconds long_case_timeout = 60s;

	/// How long after its timeout a case may still run before the driver ends as stuck
	static constexpr std::chrono::seconds watchdog_margin = 10s;

	/// Longest the start or the exit of turner-server may take before the driver ends as stuck
	static constexpr std::chrono::seconds process_watchdog_timeout = 30s;

	/// Wait for a response over UDP before the first retransmission, doubled after each
	static constexpr std::chrono::milliseconds retransmit_timeout = 500ms;

	/// Most bytes shown of a message
	static constexpr std::size_t max_trace_size = 256;
};

} // namespace turner::app_server_e2e
