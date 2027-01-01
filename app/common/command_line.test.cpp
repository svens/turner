#include <app/common/command_line.hpp>
#include <turner/session.hpp>
#include <pal/net/ip/address.hpp>
#include <pal/net/ip/address_v6.hpp>
#include <pal/net/ip/port_type.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using namespace turner::app_common;
using pal::net::ip::port_type;
using turner::transport;

using arguments = std::vector<std::pair<std::string, std::string>>;

arguments parsed (std::span<const char *const> args)
{
	arguments result;
	parse_command_line(args, [&](std::string_view name, std::string_view value)
	{
		result.emplace_back(name, value);
	});
	return result;
}

TEST_CASE("app_common/command_line")
{
	SECTION("parse_command_line: no program name")
	{
		CHECK(parsed({}).empty());
	}

	SECTION("parse_command_line: program name only")
	{
		static constexpr const char *args[]{"program"};
		CHECK(parsed(args).empty());
	}

	SECTION("parse_command_line: options and arguments")
	{
		static constexpr const char *args[]
		{
			"program",
			"--flag",
			"--name=value",
			"--name=a=b",
			"--empty=",
			"argument",
			"",
		};
		const arguments expected
		{
			{"--flag", ""},
			{"--name", "value"},
			{"--name", "a=b"},
			{"--empty", ""},
			{"", "argument"},
			{"", ""},
		};
		CHECK(parsed(args) == expected);
	}

	SECTION("to_integer")
	{
		CHECK(to_integer<std::uint16_t>("--port", "0") == 0);
		CHECK(to_integer<std::uint16_t>("--port", "65535") == 65535);
	}

	SECTION("to_integer: invalid")
	{
		const auto *const value = GENERATE(as<const char *>{}, "", "x", "1x", " 1", "-1", "65536");
		CAPTURE(value);
		CHECK_THROWS_WITH(
			to_integer<std::uint16_t>("--port", value),
			std::format("--port: invalid number '{}'", value)
		);
	}

	SECTION("to_service_endpoint and to_uri")
	{
		struct sample
		{
			const char *uri;
			const char *address;
			std::uint16_t port;
			turner::transport transport;
		};
		static constexpr sample samples[]
		{
			{"stun:192.0.2.1:1234?transport=udp", "192.0.2.1", 1234, transport::datagram},
			{"stun:192.0.2.1:1234?transport=tcp", "192.0.2.1", 1234, transport::stream},
			{"stun:[2001:db8::1]:1234?transport=udp", "2001:db8::1", 1234, transport::datagram},
		};
		const auto &sample = GENERATE(from_range(samples));
		CAPTURE(sample.uri);

		const auto endpoint = to_service_endpoint("--server", sample.uri);
		CHECK(endpoint.address == pal::net::ip::make_address(sample.address));
		CHECK(endpoint.port == port_type{sample.port});
		CHECK(endpoint.transport == sample.transport);

		const auto again = to_service_endpoint("--server", to_uri(endpoint));
		CHECK(again.address == endpoint.address);
		CHECK(again.port == endpoint.port);
		CHECK(again.transport == endpoint.transport);
	}

	SECTION("to_service_endpoint: invalid")
	{
		const auto *const value = GENERATE(as<const char *>{},
			"",
			"192.0.2.1:1234",
			"turn:192.0.2.1:1234",
			"stun:example.org"
		);
		CAPTURE(value);
		CHECK_THROWS_WITH(
			to_service_endpoint("--server", value),
			std::format("--server: invalid endpoint '{}'", value)
		);
	}

	SECTION("to_uri: without IPv6 zone")
	{
		const auto loopback = pal::net::ip::address_v6::loopback;
		const service_endpoint endpoint
		{
			.transport = transport::stream,
			.address = pal::net::ip::make_address_v6(loopback.to_bytes(), 1),
			.port = port_type{1234},
		};
		CHECK(to_service_endpoint("--server", to_uri(endpoint)).address == loopback);
	}
}

} // namespace
