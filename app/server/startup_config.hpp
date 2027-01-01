#pragma once

/**
 * \file app/server/startup_config.hpp
 * Configuration read once at startup
 */

#include <pal/net/ip/address.hpp>
#include <pal/net/ip/port_type.hpp>
#include <string_view>
#include <vector>

namespace turner::app_server
{

/// Configuration read once at startup and immutable while the service runs. Every port is served on every address.
struct startup_config
{
	/// Addresses to listen on
	std::vector<pal::net::ip::address> addresses{};

	/// UDP port, or 0 for a free one per address
	pal::net::ip::port_type udp_port = pal::net::ip::port_type::stun;

	/// TCP port, or 0 for a free one per address
	pal::net::ip::port_type tcp_port = pal::net::ip::port_type::stun;

	/// Set value from command line option \a name with \a value. Return false if there is no such option. Throws
	/// \c std::runtime_error if \a value is invalid.
	[[nodiscard]] bool set_option (std::string_view name, std::string_view value);
};

} // namespace turner::app_server
