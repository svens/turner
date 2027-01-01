#pragma once

/**
 * \file turner/server/event.hpp
 * Server events: action verbs, and per input its argument struct with its result type nested in it
 *
 * Bytes of an action refer to a buffer passed to the input, or to constant data with static storage duration.
 */

#include <turner/server/id.hpp>
#include <pal/net/ip/tcp.hpp>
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

/// Close the stream of the input and drop its bytes; its client channel is already released
struct close
{
};

/// Datagram received on a service socket: a server socket bound to an advertised service address
struct service_datagram
{
	/// Service socket's local endpoint
	pal::net::ip::udp::endpoint local;

	/// Sender's endpoint
	pal::net::ip::udp::endpoint remote;

	/// Receive buffer, holding \a payload with headroom before and tailroom after it. From the start of \a payload
	/// it has capacity for the largest response the server builds.
	std::span<std::byte> buffer;

	/// Received bytes, inside \a buffer
	std::span<std::byte> payload;

	/// Result of a service datagram input
	struct result
	{
		/// Action to carry out
		std::variant<ignore, reply> action;
	};
};

/// Stream connection accepted on a service socket, opened on its first received bytes
struct service_stream_opened
{
	/// Service socket's local endpoint
	pal::net::ip::tcp::endpoint local;

	/// Client's endpoint
	pal::net::ip::tcp::endpoint remote;

	/// Stream accepted: the host keeps the connection open
	struct accept
	{
		/// Client channel of the opened stream
		client_channel_id channel;
	};

	/// Stream refused: the host closes the connection
	struct refuse
	{
	};

	/// Result of a stream opened input
	struct result
	{
		/// Action to carry out
		std::variant<accept, refuse> action;
	};
};

/// Bytes received on an opened service stream
struct service_stream_data
{
	/// Client channel of the stream
	client_channel_id channel;

	/// Received bytes not consumed yet, oldest first; non-empty
	std::span<std::byte> received;

	/// Buffer a response is written to, outside \a received, with capacity for the largest response the server
	/// builds
	std::span<std::byte> response;

	/// Number of bytes at the start of \a received the server is done with: the host drops them
	struct consumed
	{
		/// Number of bytes
		std::size_t size;
	};

	/// The server needs more bytes before the next stream data input. The action is always server::ignore.
	struct need_more
	{
		/// Number of bytes needed from the start of \a received, those already received included
		std::size_t total_size;
	};

	/// Result of a stream data input
	struct result
	{
		/// Action to carry out
		std::variant<ignore, reply, close> action;

		/// Bytes consumed, or more bytes needed; without meaning if \c action is server::close
		std::variant<consumed, need_more> size{};
	};
};

/// Service stream connection closed by the client
struct service_stream_closed
{
	/// Client channel of the stream
	client_channel_id channel;
};

} // namespace turner::server
