#include <app/server_test/scenario/test.hpp>
#include <app/server_test/client.hpp>
#include <app/server_test/host.hpp>
#include <app/server_test/network.hpp>
#include <app/server_test/transport.hpp>
#include <turner/server/event.hpp>
#include <turner/session.hpp>
#include <turner/test.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <tuple>
#include <variant>
#include <vector>

namespace
{

using turner::server::ignore;
using turner::server_test::client;
using turner::server_test::consumed;
using turner::server_test::host;
using turner::server_test::network;
using turner::server_test::opened;
using turner::server_test::tcp_v4;
using turner::server_test::tcp_v6;
using turner::server_test::udp_v4;
using turner::server_test::udp_v6;
using turner_test::framed;
using turner_test::msturn_message::allocate_request;

template <typename Transport>
std::vector<std::byte> allocate_request_over ()
{
	if constexpr (Transport::kind == turner::transport::stream)
	{
		return framed(allocate_request);
	}
	else
	{
		return {allocate_request.begin(), allocate_request.end()};
	}
}

TEMPLATE_TEST_CASE("MS-TURN request from a new client", "", __turner_server_test_transports)
{
	network network;
	host host{network};
	client<TestType> client{network};

	WHEN("the client sends an MS-TURN request")
	{
		const auto request = allocate_request_over<TestType>();
		client.send_bytes(request);
		host.run();

		THEN("it is handled without closing")
		{
			if constexpr (TestType::kind == turner::transport::stream)
			{
				std::ignore = opened(host, 0);
				REQUIRE(host.service_stream_data_results.size() == 1);
				CHECK(consumed(host.service_stream_data_results[0]) == request.size());
				CHECK(host.client_channel_close_calls.empty());
				CHECK_FALSE(client.closed());
			}
			else
			{
				REQUIRE(host.service_datagram_results.size() == 1);
				CHECK(std::holds_alternative<ignore>(host.service_datagram_results[0].action));
				CHECK(client.receive_bytes().empty());
			}
		}
	}
}

} // namespace
