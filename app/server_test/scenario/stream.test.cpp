#include <app/server_test/scenario/test.hpp>
#include <app/server_test/client.hpp>
#include <app/server_test/host.hpp>
#include <app/server_test/network.hpp>
#include <app/server_test/static_config.hpp>
#include <app/server_test/transport.hpp>
#include <turner/msturn.hpp>
#include <turner/server/event.hpp>
#include <turner/server/id.hpp>
#include <turner/stun.hpp>
#include <turner/test.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cstddef>
#include <span>
#include <tuple>
#include <variant>
#include <vector>

namespace
{

using turner::app_server_test::client;
using turner::app_server_test::consumed;
using turner::app_server_test::host;
using turner::app_server_test::need_more;
using turner::app_server_test::network;
using turner::app_server_test::opened;
using turner::app_server_test::static_config;
using turner::app_server_test::tcp_v4;
using turner::app_server_test::tcp_v6;
using turner::server::client_channel_id;
using turner::server::close;
using turner::server::service_stream_opened;
using turner_test::msturn_message::pseudo_tls_client_hello;

const std::span<const std::byte> stun_request{turner_test::rfc5769::request};

TEMPLATE_TEST_CASE("stream of unknown protocol", "", __turner_app_server_test_stream_transports)
{
	network network;
	host host{network};
	client<TestType> client{network};

	client.send_bytes(turner_test::bytes("ff"));
	host.run();
	const auto channel = opened(host, 0);
	REQUIRE(client.closed());

	THEN("the server closes the stream")
	{
		REQUIRE(host.service_stream_data_results.size() == 1);
		CHECK(std::holds_alternative<close>(host.service_stream_data_results[0].action));
		CHECK(host.client_channels[channel.index()] == client_channel_id{});
	}

	WHEN("the client sends and closes")
	{
		host.clear_recordings();
		client.send_bytes(stun_request);
		client.close();
		host.run();

		THEN("no input follows")
		{
			CHECK(host.service_stream_opened_results.empty());
			CHECK(host.service_stream_data_results.empty());
			CHECK(host.service_stream_closed_inputs.empty());
		}
	}

	GIVEN("the client closed too")
	{
		client.close();
		host.run();

		WHEN("two new clients connect")
		{
			host.clear_recordings();
			turner::app_server_test::client<TestType> first{network};
			turner::app_server_test::client<TestType> second{network};
			first.send_bytes(stun_request);
			second.send_bytes(stun_request);
			host.run();

			THEN("they get distinct channels: the closed one released once")
			{
				CHECK(opened(host, 0).index() != opened(host, 1).index());
			}
		}
	}
}

TEMPLATE_TEST_CASE("pseudo-TLS", "", __turner_app_server_test_stream_transports)
{
	network network;
	host host{network};
	client<TestType> client{network};

	WHEN("the client sends pseudo-TLS ClientHello")
	{
		client.send_bytes(pseudo_tls_client_hello);
		host.run();

		THEN("the client receives the canned ServerHello and the stream opens")
		{
			const auto hello = client.receive_bytes();
			CHECK(std::ranges::equal(hello, turner::msturn::pseudo_tls_server_hello));
			std::ignore = opened(host, 0);
			CHECK(host.service_stream_data_results.empty());
			CHECK_FALSE(client.closed());
		}
	}
}

TEMPLATE_TEST_CASE("STUN request split before its cookie ends", "", __turner_app_server_test_stream_transports)
{
	network network;
	host host{network};
	client<TestType> client{network};

	WHEN("the client sends the first bytes of a STUN request")
	{
		const auto head = stun_request.first(turner::stun::cookie_offset + 2);
		client.send_bytes(head);
		host.run();

		THEN("the server needs more bytes")
		{
			REQUIRE(host.service_stream_data_results.size() == 1);
			CHECK(need_more(host.service_stream_data_results[0]) == head.size() + 1);

			AND_WHEN("the client sends the rest")
			{
				host.clear_recordings();
				client.send_bytes(stun_request.subspan(head.size()));
				host.run();

				THEN("the whole request is consumed")
				{
					REQUIRE(host.service_stream_data_results.size() == 1);
					CHECK(consumed(host.service_stream_data_results[0]) == stun_request.size());
					CHECK_FALSE(client.closed());
				}
			}
		}
	}
}

TEMPLATE_TEST_CASE("client closes its stream", "", __turner_app_server_test_stream_transports)
{
	network network;
	host host{network};
	client<TestType> client{network};

	client.send_bytes(stun_request);
	host.run();
	const auto channel = opened(host, 0);

	WHEN("the client closes")
	{
		host.clear_recordings();
		client.close();
		host.run();

		THEN("its channel is released")
		{
			CHECK(host.service_stream_closed_inputs == std::vector{channel});
			CHECK(host.client_channels[channel.index()] == client_channel_id{});

			AND_WHEN("a new client connects")
			{
				host.clear_recordings();
				turner::app_server_test::client<TestType> next{network};
				next.send_bytes(stun_request);
				host.run();

				THEN("its channel reuses the index with a new id")
				{
					const auto reused = opened(host, 0);
					CHECK(reused.index() == channel.index());
					CHECK(reused != channel);
				}
			}
		}
	}
}

TEMPLATE_TEST_CASE("client channels at their maximum", "", __turner_app_server_test_stream_transports)
{
	network network;
	host host{network};

	std::vector<client<TestType>> clients;
	for (auto i = 0U; i < static_config::max_client_channels; ++i)
	{
		clients.emplace_back(network).send_bytes(stun_request);
	}
	host.run();
	REQUIRE(host.service_stream_opened_results.size() == static_config::max_client_channels);

	WHEN("one more client connects")
	{
		host.clear_recordings();
		client<TestType> refused{network};
		refused.send_bytes(stun_request);
		host.run();

		THEN("it is refused and its connection closed")
		{
			REQUIRE(host.service_stream_opened_results.size() == 1);
			const auto &result = host.service_stream_opened_results[0];
			CHECK(std::holds_alternative<service_stream_opened::refuse>(result.action));
			CHECK(refused.closed());
			CHECK(host.service_stream_data_results.empty());

			AND_WHEN("a client closes before a further client connects")
			{
				host.clear_recordings();
				clients.front().close();
				client<TestType> further{network};
				further.send_bytes(stun_request);
				host.run();

				THEN("the further client is accepted")
				{
					std::ignore = opened(host, 0);
					CHECK_FALSE(further.closed());
				}
			}
		}
	}

	WHEN("one more client connects with pseudo-TLS ClientHello")
	{
		host.clear_recordings();
		client<TestType> refused{network};
		refused.send_bytes(pseudo_tls_client_hello);
		host.run();

		THEN("it is refused and its connection closed without ServerHello")
		{
			REQUIRE(host.service_stream_opened_results.size() == 1);
			const auto &result = host.service_stream_opened_results[0];
			CHECK(std::holds_alternative<service_stream_opened::refuse>(result.action));
			CHECK(refused.closed());
			CHECK(refused.receive_bytes().empty());
		}
	}
}

} // namespace
