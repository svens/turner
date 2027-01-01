#include <app/common/command_line.hpp>
#include <turner/uri.hpp>
#include <pal/net/ip/address_v6.hpp>
#include <cstddef>
#include <variant>

namespace turner::app_common
{

service_endpoint to_service_endpoint (std::string_view option, std::string_view value)
{
	const auto uri = uri_view::make(value);
	if (uri && uri->scheme == uri_scheme::stun)
	{
		if (const auto *address = std::get_if<pal::net::ip::address>(&uri->host.value))
		{
			return {.transport = uri->transport, .address = *address, .port = uri->port};
		}
	}
	throw std::runtime_error(std::format("{}: invalid endpoint '{}'", option, value));
}

std::string to_uri (const service_endpoint &endpoint)
{
	auto address = endpoint.address;
	if (const auto *v6 = address.v6())
	{
		address = pal::net::ip::address_v6{v6->to_bytes()};
	}
	const uri_view uri
	{
		.scheme = uri_scheme::stun,
		.host = {.value = address},
		.port = endpoint.port,
		.transport = endpoint.transport,
	};
	std::string text(uri.max_size(), '\0');
	const auto [ptr, ec] = uri.to_chars(text.data(), text.data() + text.size());
	// LCOV_EXCL_START
	if (ec != std::errc{})
	{
		throw std::system_error(std::make_error_code(ec), "endpoint URI");
	}
	// LCOV_EXCL_STOP
	text.resize(static_cast<std::size_t>(ptr - text.data()));
	return text;
}

} // namespace turner::app_common
