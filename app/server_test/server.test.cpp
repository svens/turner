#include <app/server_test/host.hpp>
#include <pal/net/ip/address_v4.hpp>
#include <pal/net/ip/port_type.hpp>
#include <pal/net/ip/udp.hpp>
#include <catch2/catch_test_macros.hpp>
#include <array>
#include <cstddef>
#include <span>
#include <variant>

namespace
{

using turner::server::ignore;
using turner::server::service_datagram;
using turner::server_test::host;
using pal::net::ip::address_v4;
using pal::net::ip::port_type;
using pal::net::ip::udp;

SCENARIO("service datagram")
{
	GIVEN("a host")
	{
		host host;
		std::array<std::byte, 64> buffer{};

		WHEN("a service datagram arrives")
		{
			const auto &action = host.deliver({
				.local = udp::endpoint{address_v4::loopback, port_type{3478}},
				.remote = udp::endpoint{address_v4::loopback, port_type{50000}},
				.buffer = buffer,
				.payload = std::span{buffer}.subspan(8, 20),
			});

			THEN("it is ignored")
			{
				CHECK(std::holds_alternative<ignore>(action));
				CHECK(host.service_datagram_actions.size() == 1);
			}
		}
	}
}

} // namespace
