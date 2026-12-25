#include <app/server_test/scenario/test.hpp>
#include <app/server_test/scenario/stream.test.hpp>
#include <app/server_test/client.hpp>
#include <app/server_test/host.hpp>
#include <app/server_test/network.hpp>
#include <app/server_test/transport.hpp>
#include <turner/protocol_error.hpp>
#include <turner/server/event.hpp>
#include <turner/session.hpp>
#include <turner/simple_client/simple_client.hpp>
#include <turner/stun.hpp>
#include <turner/test.hpp>
#include <turner/value.hpp>
#include <turner/writer.hpp>
#include <pal/result.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cstddef>
#include <span>
#include <variant>
#include <vector>

namespace
{

using turner::stun;
using turner::server::ignore;
using turner::server::reply;
using turner::server_test::client;
using turner::server_test::consumed;
using turner::server_test::host;
using turner::server_test::need_more;
using turner::server_test::network;
using turner::server_test::opened;
using turner::server_test::stun_request;
using turner::server_test::tcp_v4;
using turner::server_test::tcp_v6;
using turner::server_test::udp_v4;
using turner::server_test::udp_v6;
using turner::simple_client::simple_client;
using turner_test::stun_id;

template <typename Message>
std::vector<std::byte> make (const Message &content)
{
	simple_client<stun> client;
	auto buffer = turner_test::make_buffer();
	const auto message = client.make(stun_id, buffer, content);
	REQUIRE(message);
	return turner_test::buffer_of(*message);
}

pal::result<stun::binding::success> binding_response (std::vector<std::byte> received)
{
	simple_client<stun> client;
	return client.expect<stun::binding::success>(stun_id, received);
}

std::vector<std::byte> binding_request_with_username ()
{
	auto buffer = turner_test::make_buffer();
	const auto request = turner::message_writer<stun>{buffer, stun_id, stun::binding::request{}}
		.write(stun::credentials{.username = "user"})
		.finish()
	;
	REQUIRE(request);
	return turner_test::buffer_of(*request);
}

TEMPLATE_TEST_CASE("STUN Binding", "", __turner_server_test_transports)
{
	network network;
	host host{network};
	client<TestType> client{network};

	WHEN("the client sends a Binding request")
	{
		const auto request = make(stun::binding::request{});
		client.send_bytes(request);
		host.run();

		THEN("it receives its own endpoint")
		{
			const auto response = binding_response(client.receive_bytes());
			REQUIRE(response);
			CHECK(response->xor_mapped_address == turner::transport_address{client.endpoint()});

			if constexpr (TestType::kind == turner::transport::stream)
			{
				const auto channel = opened(host, 0);
				CHECK(host.client_channels[channel.index()] == channel);
				REQUIRE(host.service_stream_data_results.size() == 1);
				CHECK(consumed(host.service_stream_data_results[0]) == request.size());
				CHECK(host.client_channel_close_calls.empty());
				CHECK_FALSE(client.closed());
			}
		}
	}

	WHEN("the client sends a Binding request with an unknown comprehension-required attribute")
	{
		client.send_bytes(stun_request);
		host.run();

		THEN("it receives error 420 listing the attribute")
		{
			auto received = client.receive_bytes();
			const auto response = turner_test::parse<stun>(received);
			CHECK(response.type() == stun::binding::failure::type);
			CHECK(std::ranges::equal(
				response.transaction_id(),
				stun_request.subspan<stun::transaction_id_offset, sizeof(stun::transaction_id)>()
			));
			const auto failure = response.template read<stun::binding::failure>();
			REQUIRE(failure);
			CHECK(failure->error_code == turner::protocol_errc::unknown_attribute);
			CHECK(response.read(stun::unknown_attributes) == turner::attribute_type_list{{0x0024}});
		}
	}

	WHEN("the client sends a Binding indication")
	{
		client.send_bytes(make(stun::binding::indication{}));
		host.run();

		THEN("it receives nothing")
		{
			CHECK(client.receive_bytes().empty());
			if constexpr (TestType::kind == turner::transport::stream)
			{
				REQUIRE(host.service_stream_data_results.size() == 1);
				CHECK(std::holds_alternative<ignore>(host.service_stream_data_results[0].action));
				CHECK_FALSE(client.closed());
			}
			else
			{
				REQUIRE(host.service_datagram_results.size() == 1);
				CHECK(std::holds_alternative<ignore>(host.service_datagram_results[0].action));
			}
		}
	}

	WHEN("the client sends a truncated Binding request")
	{
		const auto request = binding_request_with_username();
		const auto head = std::span{request}.first(stun::header_size + 4);
		client.send_bytes(head);
		host.run();

		THEN("it receives no response")
		{
			CHECK(client.receive_bytes().empty());
			if constexpr (TestType::kind == turner::transport::stream)
			{
				REQUIRE(host.service_stream_data_results.size() == 1);
				CHECK(need_more(host.service_stream_data_results[0]) == head.size() + 1);
				CHECK_FALSE(client.closed());

				AND_WHEN("the client sends the rest")
				{
					host.clear_recordings();
					client.send_bytes(std::span{request}.subspan(head.size()));
					host.run();

					THEN("it receives the response")
					{
						REQUIRE(host.service_stream_data_results.size() == 1);
						CHECK(consumed(host.service_stream_data_results[0]) == request.size());
						CHECK(binding_response(client.receive_bytes()));
					}
				}
			}
			else
			{
				REQUIRE(host.service_datagram_results.size() == 1);
				CHECK(std::holds_alternative<ignore>(host.service_datagram_results[0].action));
			}
		}
	}

	WHEN("the client sends two Binding requests back to back")
	{
		const auto request = make(stun::binding::request{});
		if constexpr (TestType::kind == turner::transport::stream)
		{
			auto requests = request;
			requests.insert(requests.end(), request.begin(), request.end());
			client.send_bytes(requests);
		}
		else
		{
			client.send_bytes(request);
			client.send_bytes(request);
		}
		host.run();

		THEN("it receives a response to each")
		{
			std::vector<std::byte> replies;
			const auto check_reply = [&](const auto &action)
			{
				const auto *sent = std::get_if<reply>(&action);
				REQUIRE(sent != nullptr);
				CHECK(binding_response(turner_test::buffer_of(sent->data)));
				replies.insert(replies.end(), sent->data.begin(), sent->data.end());
			};

			std::vector<std::byte> received;
			if constexpr (TestType::kind == turner::transport::stream)
			{
				REQUIRE(host.service_stream_data_results.size() == 2);
				for (const auto &result: host.service_stream_data_results)
				{
					CHECK(consumed(result) == request.size());
					check_reply(result.action);
				}
				received = client.receive_bytes();
			}
			else
			{
				REQUIRE(host.service_datagram_results.size() == 2);
				for (const auto &result: host.service_datagram_results)
				{
					check_reply(result.action);
					const auto datagram = client.receive_bytes();
					received.insert(received.end(), datagram.begin(), datagram.end());
				}
			}
			CHECK(received == replies);
		}
	}

	if constexpr (TestType::kind == turner::transport::datagram)
	{
		WHEN("more bytes follow the request in its datagram")
		{
			auto request = make(stun::binding::request{});
			request.push_back(turner_test::garbage);
			client.send_bytes(request);
			host.run();

			THEN("it receives nothing")
			{
				REQUIRE(host.service_datagram_results.size() == 1);
				CHECK(std::holds_alternative<ignore>(host.service_datagram_results[0].action));
				CHECK(client.receive_bytes().empty());
			}
		}
	}
}

} // namespace
