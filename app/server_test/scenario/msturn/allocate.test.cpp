#include <app/server_test/scenario/test.hpp>
#include <app/server_test/client.hpp>
#include <app/server_test/host.hpp>
#include <app/server_test/network.hpp>
#include <app/server_test/transport.hpp>
#include <turner/msturn.hpp>
#include <turner/test.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{

using turner::app_server_test::check_ignored;
using turner::app_server_test::client;
using turner::app_server_test::host;
using turner::app_server_test::network;
using turner::app_server_test::tcp_v4;
using turner::app_server_test::tcp_v6;
using turner::app_server_test::to_wire;
using turner::app_server_test::udp_v4;
using turner::app_server_test::udp_v6;
using turner_test::msturn_message::allocate_request;

TEMPLATE_TEST_CASE("MS-TURN request from a new client", "", __turner_app_server_test_transports)
{
	network network;
	host host{network};
	client<TestType> client{network};

	WHEN("the client sends an MS-TURN request")
	{
		client.send_bytes(to_wire<turner::msturn, TestType>(allocate_request));
		host.run();

		THEN("it is ignored")
		{
			check_ignored(host, client);
		}
	}
}

} // namespace
