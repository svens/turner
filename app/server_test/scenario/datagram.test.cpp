#include <app/server_test/scenario/test.hpp>
#include <app/server_test/client.hpp>
#include <app/server_test/host.hpp>
#include <app/server_test/network.hpp>
#include <app/server_test/transport.hpp>
#include <turner/test.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <string_view>

namespace
{

using turner::app_server_test::check_ignored;
using turner::app_server_test::client;
using turner::app_server_test::host;
using turner::app_server_test::network;
using turner::app_server_test::udp_v4;
using turner::app_server_test::udp_v6;

TEMPLATE_TEST_CASE("datagram of unknown protocol", "", __turner_app_server_test_datagram_transports)
{
	network network;
	host host{network};
	client<TestType> client{network};

	const auto hex = GENERATE(as<std::string_view>{}, "ff", "");
	CAPTURE(hex);

	WHEN("the client sends the datagram")
	{
		client.send_bytes(turner_test::to_bytes(hex));
		host.run();

		THEN("it is ignored")
		{
			check_ignored(host, client);
		}
	}
}

} // namespace
