#include <app/server_test/scenario/test.hpp>
#include <app/server_test/client.hpp>
#include <app/server_test/host.hpp>
#include <app/server_test/network.hpp>
#include <app/server_test/transport.hpp>
#include <turner/protocol_error.hpp>
#include <turner/server/event.hpp>
#include <turner/server/id.hpp>
#include <turner/session.hpp>
#include <turner/simple_client/simple_client.hpp>
#include <turner/simple_client/stun.test.hpp>
#include <turner/test.hpp>
#include <turner/value.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <system_error>
#include <variant>
#include <vector>

#define __turner_app_server_test_messages stun_over<udp_v4>, stun_over<udp_v6>, stun_over<tcp_v4>, stun_over<tcp_v6>

namespace
{

using turner::app_server_test::append_unknown_attributes;
using turner::app_server_test::check_ignored;
using turner::app_server_test::check_observed;
using turner::app_server_test::client;
using turner::app_server_test::consumed;
using turner::app_server_test::from_wire;
using turner::app_server_test::host;
using turner::app_server_test::need_more;
using turner::app_server_test::network;
using turner::app_server_test::opened;
using turner::app_server_test::session_channel;
using turner::app_server_test::tcp_v4;
using turner::app_server_test::tcp_v6;
using turner::app_server_test::to_wire;
using turner::app_server_test::udp_v4;
using turner::app_server_test::udp_v6;
using turner::app_server_test::unknown_attributes;
using turner::server::client_channel_id;
using turner::server::close;
using turner::simple_client::simple_client;

template <typename Transport>
struct stun_over: turner_test::simple_client::stun_binding
{
	using transport = Transport;
	static constexpr auto observed_request = "[stun::binding request]{txn=0102030405060708090a0b0c}";
	static constexpr auto observed_420 = "[stun::binding failure]{txn=0102030405060708090a0b0c;0x0009=420}";
};

constexpr std::uint16_t unknown_method_request = 0x0002;

template <typename Fixture>
std::vector<std::byte> make_request_with_unknown_attributes ()
{
	auto message = turner_test::buffer_of(Fixture::request_bytes);
	append_unknown_attributes<typename Fixture::protocol_type>(message);
	return message;
}

template <typename Fixture>
std::vector<std::byte> make_malformed_request ()
{
	auto message = make_request_with_unknown_attributes<Fixture>();
	message[message.size() - 5] = std::byte{0xff};
	return message;
}

template <typename Fixture>
std::error_code response_error (std::span<const std::byte> received)
{
	using protocol = typename Fixture::protocol_type;
	using success = typename Fixture::method::success;
	auto message = from_wire<protocol, typename Fixture::transport>(received);
	const auto response = simple_client<protocol>{}.template expect<success>(Fixture::transaction_id, message);
	return response ? std::error_code{} : response.error();
}

template <typename Fixture>
void check_answered (std::span<const std::byte> received)
{
	const auto error = response_error<Fixture>(received);
	CAPTURE(error);
	CHECK((!error || error.category() == turner::protocol_error_category()));
}

TEMPLATE_TEST_CASE("message boundaries", "", __turner_app_server_test_messages)
{
	using protocol = typename TestType::protocol_type;
	using transport = typename TestType::transport;

	network network;
	host host{network};
	client<transport> client{network};
	const auto request = to_wire<protocol, transport>(make_request_with_unknown_attributes<TestType>());

	WHEN("the client sends a truncated request")
	{
		const auto head = std::span{request}.first(request.size() - 1);
		client.send_bytes(head);
		host.run();

		if constexpr (transport::kind == turner::transport::stream)
		{
			THEN("the server waits for the rest")
			{
				CHECK(client.receive_bytes().empty());
				REQUIRE(host.service_stream_data_results.size() == 1);
				CHECK(need_more(host.service_stream_data_results[0]) == request.size());
				CHECK_FALSE(client.closed());
				CHECK(host.observations.empty());

				AND_WHEN("the client sends the rest")
				{
					const auto channel = opened(host, 0);
					host.clear_recordings();
					client.send_bytes(std::span{request}.subspan(head.size()));
					host.run();

					THEN("it receives the response")
					{
						REQUIRE(host.service_stream_data_results.size() == 1);
						CHECK(consumed(host.service_stream_data_results[0]) == request.size());
						check_answered<TestType>(client.receive_bytes());
						check_observed(host, channel,
						{
							TestType::observed_request,
							TestType::observed_420,
						});
					}
				}
			}
		}
		else
		{
			THEN("it is ignored")
			{
				check_ignored(host, client);
			}
		}
	}

	if constexpr (transport::kind == turner::transport::stream)
	{
		WHEN("the client sends two requests back to back")
		{
			client.send_bytes(request);
			client.send_bytes(request);
			host.run();

			THEN("it receives a response to each")
			{
				REQUIRE(host.service_stream_data_results.size() == 2);
				CHECK(consumed(host.service_stream_data_results[0]) == request.size());
				CHECK(consumed(host.service_stream_data_results[1]) == request.size());
				const auto received = client.receive_bytes();
				const auto responses = std::span{received};
				check_answered<TestType>(responses.first(responses.size() / 2));
				check_answered<TestType>(responses.subspan(responses.size() / 2));

				check_observed(host, opened(host, 0),
				{
					TestType::observed_request,
					TestType::observed_420,
					TestType::observed_request,
					TestType::observed_420,
				});
			}
		}

		WHEN("the client sends a malformed message between two requests")
		{
			client.send_bytes(request);
			client.send_bytes(to_wire<protocol, transport>(make_malformed_request<TestType>()));
			client.send_bytes(request);
			host.run();

			THEN("it receives the first response and the server closes the stream")
			{
				check_answered<TestType>(client.receive_bytes());
				REQUIRE(host.service_stream_data_results.size() == 2);
				CHECK(consumed(host.service_stream_data_results[0]) == request.size());
				CHECK(std::holds_alternative<close>(host.service_stream_data_results[1].action));
				CHECK(host.client_channels[opened(host, 0).index()] == client_channel_id{});
				CHECK(client.closed());
				check_observed(host, opened(host, 0),
				{
					TestType::observed_request,
					TestType::observed_420,
				});
			}
		}
	}
	else
	{
		WHEN("more bytes follow the request in its datagram")
		{
			auto bytes = request;
			bytes.push_back(turner_test::garbage);
			client.send_bytes(bytes);
			host.run();

			THEN("it is ignored")
			{
				check_ignored(host, client);
			}
		}
	}
}

TEMPLATE_TEST_CASE("message not accepted", "", __turner_app_server_test_messages)
{
	using protocol = typename TestType::protocol_type;
	using transport = typename TestType::transport;

	network network;
	host host{network};
	client<transport> client{network};

	WHEN("the client sends a request with unknown comprehension-required attributes")
	{
		client.send_bytes(to_wire<protocol, transport>(make_request_with_unknown_attributes<TestType>()));
		host.run();

		THEN("it receives error 420 listing them")
		{
			const auto received = client.receive_bytes();
			CHECK(response_error<TestType>(received) == turner::protocol_errc::unknown_attribute);
			auto message = from_wire<protocol, transport>(received);
			CHECK(turner_test::parse<protocol>(message).read(protocol::unknown_attributes)
				==
				turner::attribute_type_list{unknown_attributes}
			);
			const auto channel = session_channel<transport>(host);
			check_observed(host, channel, {TestType::observed_request, TestType::observed_420});
		}
	}

	WHEN("the client sends a message the server does not handle")
	{
		const auto type = GENERATE(
			as<std::uint16_t>{},
			TestType::method::success::type,
			unknown_method_request
		);
		CAPTURE(type);
		client.send_bytes(to_wire<protocol, transport>(turner_test::make_message<protocol>(type)));
		host.run();

		THEN("it is ignored")
		{
			check_ignored(host, client);
		}
	}
}

} // namespace
