#pragma once

/**
 * \file turner/server/event.hpp
 * Server events: action verbs, and per input its argument struct with its result type nested in it
 *
 * Bytes of an action refer to a buffer passed to the input or to storage of the server and stay valid until the next
 * input.
 */

#include <pal/net/ip/udp.hpp>
#include <cstddef>
#include <span>
#include <variant>

namespace turner::server
{

/// Ignore the input's bytes; send nothing
struct ignore
{
};

/// Send \a data back to the sender of the input
struct reply
{
	/// Bytes to send
	std::span<const std::byte> data;
};

/// Datagram received on a service socket: a server socket bound to an advertised service address
struct service_datagram
{
	/// Service socket's local endpoint
	pal::net::ip::udp::endpoint local;

	/// Sender's endpoint
	pal::net::ip::udp::endpoint remote;

	/// Receive buffer, holding \a payload with headroom before and tailroom after it
	std::span<std::byte> buffer;

	/// Received bytes, inside \a buffer
	std::span<std::byte> payload;

	/// Action after a service datagram input
	using action = std::variant<ignore, reply>;
};

} // namespace turner::server
