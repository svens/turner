#pragma once

/**
 * \file app/server_test/scenario/test.hpp
 * Helpers shared by scenarios
 * \internal
 */

#include <app/server_test/host.hpp>
#include <app/server_test/transport.hpp>
#include <turner/server/event.hpp>
#include <turner/server/id.hpp>
#include <turner/test.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>
#include <variant>

#define __turner_server_test_transports udp_v4, udp_v6, tcp_v4, tcp_v6
#define __turner_server_test_datagram_transports udp_v4, udp_v6
#define __turner_server_test_stream_transports tcp_v4, tcp_v6

namespace turner::server_test
{

inline const std::span<const std::byte> stun_request{turner_test::rfc5769::request};

inline std::size_t consumed (const server::service_stream_data::result &result)
{
	const auto *size = std::get_if<server::service_stream_data::consumed>(&result.size);
	REQUIRE(size != nullptr);
	return size->size;
}

inline server::client_channel_id opened (const host &host, std::size_t index)
{
	REQUIRE(host.service_stream_opened_results.size() > index);
	const auto &action = host.service_stream_opened_results[index].action;
	const auto *accept = std::get_if<server::service_stream_opened::accept>(&action);
	REQUIRE(accept != nullptr);
	return accept->channel;
}

} // namespace turner::server_test
