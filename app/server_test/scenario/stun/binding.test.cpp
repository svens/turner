#include <app/server_test/scenario/test.hpp>
#include <app/server_test/client.hpp>
#include <app/server_test/host.hpp>
#include <app/server_test/network.hpp>
#include <app/server_test/transport.hpp>
#include <turner/simple_client/simple_client.hpp>
#include <turner/stun.hpp>
#include <turner/test.hpp>
#include <turner/value.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <format>

namespace
{

using turner::stun;
using turner::app_server_test::append_unknown_attributes;
using turner::app_server_test::check_ignored;
using turner::app_server_test::check_observed;
using turner::app_server_test::client;
using turner::app_server_test::host;
using turner::app_server_test::network;
using turner::app_server_test::session_channel;
using turner::app_server_test::tcp_v4;
using turner::app_server_test::tcp_v6;
using turner::app_server_test::udp_v4;
using turner::app_server_test::udp_v6;
using turner::simple_client::simple_client;
using turner_test::make_message;
using turner_test::stun_id;

TEMPLATE_TEST_CASE("STUN Binding", "", __turner_app_server_test_transports)
{
	network network;
	host host{network};
	client<TestType> client{network};

	WHEN("the client sends a Binding request")
	{
		client.send_bytes(make_message<stun>(stun::binding::request{}));
		host.run();

		THEN("it receives its own endpoint")
		{
			auto received = client.receive_bytes();
			const auto response = simple_client<stun>{}.expect<stun::binding::success>(stun_id, received);
			REQUIRE(response);
			CHECK(response->xor_mapped_address == turner::transport_address{client.endpoint()});

			check_observed(host, session_channel<TestType>(host),
			{
				"[stun::binding request]{txn=0102030405060708090a0b0c}",
				std::format(
					"[stun::binding success]{{txn=0102030405060708090a0b0c;0x0020={}}}",
					client.endpoint()
				),
			});
		}
	}

	WHEN("the client sends a Binding indication")
	{
		client.send_bytes(make_message<stun>(stun::binding::indication{}));
		host.run();

		THEN("it is ignored")
		{
			check_ignored(host, client);
		}
	}

	WHEN("the client sends a Binding indication with unknown comprehension-required attributes")
	{
		auto indication = make_message<stun>(stun::binding::indication{});
		append_unknown_attributes<stun>(indication);
		client.send_bytes(indication);
		host.run();

		THEN("it is ignored")
		{
			check_ignored(host, client);
		}
	}
}

} // namespace
