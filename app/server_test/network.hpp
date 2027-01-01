#pragma once

/**
 * \file app/server_test/network.hpp
 * Passive in-memory network
 */

#include <pal/net/ip/port_type.hpp>
#include <pal/net/ip/tcp.hpp>
#include <pal/net/ip/udp.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace turner::app_server_test
{

/// Datagrams and connections in flight, stamped with one network-wide sequence. It references no one: remote sides
/// and the host put items in and take them out.
class network
{
public:

	/// Bytes in flight
	using bytes = std::vector<std::byte>;

	/// Network-wide sequence stamp; 0 marks none
	using sequence_type = uint64_t;

	/// Datagram in flight
	struct datagram
	{
		/// Sequence of the send
		sequence_type sequence;

		/// Sender's endpoint
		pal::net::ip::udp::endpoint source;

		/// Receiver's endpoint
		pal::net::ip::udp::endpoint destination;

		/// Payload
		bytes data;
	};

	/// Connection between a remote endpoint and an endpoint of the host
	struct connection
	{
		/// Remote endpoint
		pal::net::ip::tcp::endpoint remote;

		/// Host's endpoint
		pal::net::ip::tcp::endpoint local;

		/// Sent by the remote side
		struct
		{
			/// Bytes not taken by the host, oldest first
			bytes data{};

			/// Sequence of the oldest send the host has not seen, or 0
			sequence_type unseen_send = 0;

			/// Sequence of the remote side's close the host has not seen, or 0
			sequence_type unseen_close = 0;
		} to_host{};

		/// Sent by the host
		struct
		{
			/// Bytes not received by the remote side, oldest first
			bytes data{};

			/// Whether the host closed the connection
			bool closed = false;
		} from_host{};
	};

	/// Datagram reached its destination
	struct datagram_arrived
	{
		/// The datagram, removed from datagrams
		network::datagram received;
	};

	/// Bytes the host has not seen arrived on connection \a index
	struct stream_bytes_arrived
	{
		/// Index in connections
		std::size_t index;
	};

	/// Remote side closed connection \a index after all its bytes the host has seen
	struct stream_closed
	{
		/// Index in connections
		std::size_t index;
	};

	/// Item the host has not seen
	using event = std::variant<datagram_arrived, stream_bytes_arrived, stream_closed>;

	/// Datagrams in flight in sequence order
	std::vector<datagram> datagrams{};

	/// Connections in the order opened
	std::vector<connection> connections{};

	/// Return the next unused remote port
	[[nodiscard]] pal::net::ip::port_type next_remote_port () noexcept;

	/// Send datagram \a data from \a source to \a destination
	void send_to (
		const pal::net::ip::udp::endpoint &source,
		const pal::net::ip::udp::endpoint &destination,
		std::span<const std::byte> data
	);

	/// Open connection between \a remote and host's \a local and return its index
	[[nodiscard]] std::size_t connect (
		const pal::net::ip::tcp::endpoint &remote,
		const pal::net::ip::tcp::endpoint &local
	);

	/// Send \a data from the remote side on connection \a index
	void send (std::size_t index, std::span<const std::byte> data);

	/// Close connection \a index from the remote side
	void close (std::size_t index) noexcept;

	/// Take the item with the lowest sequence among datagrams to \a destinations and connection bytes or closes the
	/// host has not seen, or return empty if there is none. A taken item is seen: a datagram is removed, bytes stay
	/// in their connection until the next send marks them unseen again.
	[[nodiscard]] std::optional<event> take (std::span<const pal::net::ip::udp::endpoint> destinations);

private:

	sequence_type sequence_ = 0;
	pal::net::ip::port_type next_remote_port_{50000};
};

} // namespace turner::app_server_test
