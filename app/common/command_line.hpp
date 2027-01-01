#pragma once

/**
 * \file app/common/command_line.hpp
 * Command line of the apps
 */

#include <turner/session.hpp>
#include <pal/net/ip/address.hpp>
#include <pal/net/ip/port_type.hpp>
#include <charconv>
#include <concepts>
#include <format>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace turner::app_common
{

/// Call \a handler with name and value of every argument in \a args after the program name. The value of an option
/// without one is empty, and so is the name of an argument that is not an option.
template <std::invocable<std::string_view, std::string_view> F>
void parse_command_line (std::span<const char *const> args, F handler)
{
	for (const auto *entry: args.subspan(args.empty() ? 0 : 1))
	{
		const std::string_view arg{entry};
		if (!arg.starts_with("--"))
		{
			handler(std::string_view{}, arg);
			continue;
		}
		const auto assign = arg.find('=');
		handler(
			arg.substr(0, assign),
			assign == arg.npos ? std::string_view{} : arg.substr(assign + 1)
		);
	}
}

/// Return integer parsed from all of \a value of \a option. Throws \c std::runtime_error if it is not one or does not
/// fit.
template <std::integral T>
[[nodiscard]] T to_integer (std::string_view option, std::string_view value)
{
	T result{};
	const auto *const first = value.data();
	const auto *const last = first + value.size();
	const auto [ptr, ec] = std::from_chars(first, last, result);
	if (ec != std::errc{} || ptr != last)
	{
		throw std::runtime_error(std::format("{}: invalid number '{}'", option, value));
	}
	return result;
}

/// Service endpoint of a server, written as STUN URI
struct service_endpoint
{
	/// Transport
	turner::transport transport;

	/// IP address
	pal::net::ip::address address;

	/// Port
	pal::net::ip::port_type port;
};

/// Return endpoint parsed from URI \a value of \a option. Throws \c std::runtime_error if it is not a \c stun URI with
/// IP address as host.
[[nodiscard]] service_endpoint to_service_endpoint (std::string_view option, std::string_view value);

/// Return \a endpoint as STUN URI, without IPv6 zone
[[nodiscard]] std::string to_uri (const service_endpoint &endpoint);

} // namespace turner::app_common
