#include <app/server_test/scenario/test.hpp>
#include <app/server_test/client.hpp>
#include <app/server_test/host.hpp>
#include <app/server_test/network.hpp>
#include <app/server_test/transport.hpp>
#include <turner/server/event.hpp>
#include <turner/session.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <variant>

namespace
{

using turner::server::ignore;
using turner::server_test::client;
using turner::server_test::consumed;
using turner::server_test::host;
using turner::server_test::network;
using turner::server_test::opened;
using turner::server_test::stun_request;
using turner::server_test::tcp_v4;
using turner::server_test::tcp_v6;
using turner::server_test::udp_v4;
using turner::server_test::udp_v6;

TEMPLATE_TEST_CASE("STUN request from a new client", "", __turner_server_test_transports)
{
	network network;
	host host{network};
	client<TestType> client{network};

	WHEN("the client sends a STUN request")
	{
		client.send_bytes(stun_request);
		host.run();

		THEN("it is handled without closing")
		{
			if constexpr (TestType::kind == turner::transport::stream)
			{
				const auto channel = opened(host, 0);
				CHECK(host.client_channels[channel.index()] == channel);
				REQUIRE(host.service_stream_data_results.size() == 1);
				const auto &result = host.service_stream_data_results[0];
				CHECK(std::holds_alternative<ignore>(result.action));
				CHECK(consumed(result) == stun_request.size());
				CHECK(host.client_channel_close_calls.empty());
				CHECK_FALSE(client.closed());
			}
			else
			{
				REQUIRE(host.service_datagram_results.size() == 1);
				CHECK(std::holds_alternative<ignore>(host.service_datagram_results[0].action));
			}
		}
	}
}

} // namespace
