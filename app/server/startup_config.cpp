#include <app/server/startup_config.hpp>
#include <app/common/command_line.hpp>
#include <cstdint>
#include <format>
#include <stdexcept>

namespace turner::app_server
{

namespace
{

pal::net::ip::address to_address (std::string_view option, std::string_view value)
{
	const auto address = pal::net::ip::make_address(value);
	if (!address)
	{
		throw std::runtime_error(std::format("{}: invalid address '{}'", option, value));
	}
	return *address;
}

pal::net::ip::port_type to_port (std::string_view option, std::string_view value)
{
	return pal::net::ip::port_type{app_common::to_integer<std::uint16_t>(option, value)};
}

} // namespace

bool startup_config::set_option (std::string_view name, std::string_view value)
{
	if (name == "--listen")
	{
		addresses.push_back(to_address(name, value));
	}
	else if (name == "--udp-port")
	{
		udp_port = to_port(name, value);
	}
	else if (name == "--tcp-port")
	{
		tcp_port = to_port(name, value);
	}
	else
	{
		return false;
	}
	return true;
}

} // namespace turner::app_server
