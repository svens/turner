#pragma once

/**
 * \file app/server_test/scenario/test.hpp
 * Helpers shared by scenarios
 * \internal
 */

#include <app/server_test/client.hpp>
#include <app/server_test/host.hpp>
#include <app/server_test/transport.hpp>
#include <turner/msturn.hpp>
#include <turner/server/event.hpp>
#include <turner/server/id.hpp>
#include <turner/session.hpp>
#include <turner/test.hpp>
#include <catch2/catch_test_macros.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

#define __turner_app_server_test_transports udp_v4, udp_v6, tcp_v4, tcp_v6
#define __turner_app_server_test_datagram_transports udp_v4, udp_v6
#define __turner_app_server_test_stream_transports tcp_v4, tcp_v6

namespace turner::app_server_test
{

inline constexpr std::uint16_t unknown_attributes[]{0x0024, 0x0025};

template <typename Protocol>
void append_unknown_attributes (std::vector<std::byte> &message)
{
	for (const auto type: unknown_attributes)
	{
		turner_test::append<Protocol>(message, type, "test");
	}
}

template <typename Protocol, typename Transport>
constexpr bool is_framed = std::same_as<Protocol, msturn> && Transport::kind == turner::transport::stream;

template <typename Protocol, typename Transport>
std::vector<std::byte> to_wire (std::span<const std::byte> message)
{
	if constexpr (is_framed<Protocol, Transport>)
	{
		return turner_test::framed(message);
	}
	else
	{
		return turner_test::buffer_of(message);
	}
}

template <typename Protocol, typename Transport>
std::vector<std::byte> from_wire (std::span<const std::byte> received)
{
	if constexpr (is_framed<Protocol, Transport>)
	{
		const auto frame = msturn::parse_frame(received, received.size());
		REQUIRE(frame);
		return turner_test::buffer_of(frame->payload());
	}
	else
	{
		return turner_test::buffer_of(received);
	}
}

inline std::size_t consumed (const server::service_stream_data::result &result)
{
	const auto *size = std::get_if<server::service_stream_data::consumed>(&result.size);
	REQUIRE(size != nullptr);
	return size->size;
}

inline std::size_t need_more (const server::service_stream_data::result &result)
{
	const auto *size = std::get_if<server::service_stream_data::need_more>(&result.size);
	REQUIRE(size != nullptr);
	return size->total_size;
}

inline server::client_channel_id opened (const host &host, std::size_t index)
{
	REQUIRE(host.service_stream_opened_results.size() > index);
	const auto &action = host.service_stream_opened_results[index].action;
	const auto *accept = std::get_if<server::service_stream_opened::accept>(&action);
	REQUIRE(accept != nullptr);
	return accept->channel;
}

template <typename Transport>
server::client_channel_id session_channel (const host &host)
{
	if constexpr (Transport::kind == turner::transport::stream)
	{
		return opened(host, 0);
	}
	else
	{
		return {};
	}
}

inline void check_observed (
	const host &host,
	server::client_channel_id channel,
	const std::vector<std::string> &expected)
{
	std::vector<std::string> observed;
	for (const auto &observation: host.observations)
	{
		CHECK(observation.channel == channel);
		observed.push_back(observation.text);
	}
	CHECK(observed == expected);
}

template <typename Transport>
void check_ignored (const host &host, client<Transport> &client)
{
	CHECK(client.receive_bytes().empty());
	CHECK(host.observations.empty());
	if constexpr (Transport::kind == turner::transport::stream)
	{
		REQUIRE(host.service_stream_data_results.size() == 1);
		CHECK(std::holds_alternative<server::ignore>(host.service_stream_data_results[0].action));
		std::ignore = consumed(host.service_stream_data_results[0]);
		CHECK_FALSE(client.closed());
	}
	else
	{
		REQUIRE(host.service_datagram_results.size() == 1);
		CHECK(std::holds_alternative<server::ignore>(host.service_datagram_results[0].action));
	}
}

} // namespace turner::app_server_test
