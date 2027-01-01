#include <app/server_test/network.hpp>
#include <app/server_test/transport.hpp>
#include <catch2/catch_test_macros.hpp>
#include <array>
#include <cstddef>
#include <optional>
#include <variant>

namespace
{

using turner::app_server_test::network;
using turner::app_server_test::tcp_v4;
using turner::app_server_test::udp_v4;

template <typename Event>
Event taken (const std::optional<network::event> &item)
{
	REQUIRE(item.has_value());
	const auto *event = std::get_if<Event>(&*item);
	REQUIRE(event != nullptr);
	return *event;
}

std::size_t connect (network &network)
{
	return network.connect(tcp_v4::loopback(network.next_remote_port()), tcp_v4::service_endpoint());
}

TEST_CASE("network")
{
	network network;
	const auto service = udp_v4::service_endpoint();
	const auto remote = udp_v4::loopback(network.next_remote_port());
	const std::array destinations{service};
	const std::array data{std::byte{0x01}};

	SECTION("next remote port")
	{
		CHECK(network.next_remote_port() != network.next_remote_port());
	}

	SECTION("nothing pending")
	{
		CHECK_FALSE(network.take(destinations).has_value());
	}

	SECTION("datagram to destination")
	{
		network.send_to(remote, service, data);
		const auto datagram = taken<network::datagram_arrived>(network.take(destinations)).received;
		CHECK(datagram.source == remote);
		CHECK(datagram.destination == service);
		CHECK(network.datagrams.empty());
		CHECK_FALSE(network.take(destinations).has_value());
	}

	SECTION("datagram to other endpoint")
	{
		network.send_to(service, remote, data);
		CHECK_FALSE(network.take(destinations).has_value());
		CHECK(network.datagrams.size() == 1);
	}

	SECTION("lowest sequence first")
	{
		const auto connection = connect(network);
		network.send(connection, data);
		network.send_to(remote, service, data);
		CHECK(taken<network::stream_bytes_arrived>(network.take(destinations)).index == connection);
		CHECK(taken<network::datagram_arrived>(network.take(destinations)).received.source == remote);
	}

	SECTION("sends merge until seen")
	{
		const auto connection = connect(network);
		network.send(connection, data);
		network.send(connection, data);
		CHECK(taken<network::stream_bytes_arrived>(network.take(destinations)).index == connection);
		CHECK(network.connections[connection].to_host.data.size() == 2 * data.size());
		CHECK_FALSE(network.take(destinations).has_value());

		network.send(connection, data);
		CHECK(taken<network::stream_bytes_arrived>(network.take(destinations)).index == connection);
	}

	SECTION("close after bytes")
	{
		const auto connection = connect(network);
		network.send(connection, data);
		network.close(connection);
		CHECK(taken<network::stream_bytes_arrived>(network.take(destinations)).index == connection);
		CHECK(taken<network::stream_closed>(network.take(destinations)).index == connection);
		CHECK_FALSE(network.take(destinations).has_value());
	}
}

} // namespace
