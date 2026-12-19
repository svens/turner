#include <app/server_test/scenario/test.hpp>
#include <app/server_test/client.hpp>
#include <app/server_test/host.hpp>
#include <app/server_test/network.hpp>
#include <app/server_test/transport.hpp>
#include <turner/server/event.hpp>
#include <turner/test.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <variant>

namespace
{

using turner::server::ignore;
using turner::server_test::client;
using turner::server_test::host;
using turner::server_test::network;
using turner::server_test::udp_v4;
using turner::server_test::udp_v6;
using turner_test::msturn_message::mturn_packet;

TEMPLATE_TEST_CASE("MTURN packet with unknown session id", "", __turner_server_test_datagram_transports)
{
	network network;
	host host{network};
	client<TestType> client{network};

	WHEN("the packet arrives from a new endpoint")
	{
		client.send_bytes(mturn_packet);
		host.run();

		THEN("it is ignored")
		{
			REQUIRE(host.service_datagram_results.size() == 1);
			CHECK(std::holds_alternative<ignore>(host.service_datagram_results[0].action));
			CHECK(client.receive_bytes().empty());
		}
	}
}

} // namespace
