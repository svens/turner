#pragma once

/**
 * \file app/server_test/client.hpp
 * Fake client
 */

#include <app/server_test/network.hpp>
#include <app/server_test/violation.hpp>
#include <turner/session.hpp>
#include <algorithm>
#include <cstddef>
#include <limits>
#include <span>
#include <utility>

namespace turner::app_server_test
{

/// Client sending raw bytes over \a Transport to the host's service endpoint
template <typename Transport>
class client
{
public:

	/// Construct client on \a network with the next unused client port
	explicit client (network &network) noexcept
		: network_{network}
		, endpoint_{Transport::loopback(network.next_remote_port())}
	{
	}

	/// Return this client's endpoint
	[[nodiscard]] const typename Transport::endpoint &endpoint () const noexcept
	{
		return endpoint_;
	}

	/// Send \a data as one datagram, or as one write on the connection, connecting on first use
	void send_bytes (std::span<const std::byte> data)
	{
		if constexpr (Transport::kind == transport::datagram)
		{
			network_.send_to(endpoint_, Transport::service_endpoint(), data);
		}
		else
		{
			if (closed_by_client_)
			{
				violation("client sends after closing");
			}
			if (connection_ == none)
			{
				connection_ = network_.connect(endpoint_, Transport::service_endpoint());
			}
			network_.send(connection_, data);
		}
	}

	/// Return and drop bytes the host sent: the oldest datagram, or all bytes on the connection
	[[nodiscard]] network::bytes receive_bytes ()
	{
		network::bytes received{};
		if constexpr (Transport::kind == transport::datagram)
		{
			const auto it = std::ranges::find_if(
				network_.datagrams,
				[this](const auto &datagram) { return datagram.destination == endpoint_; }
			);
			if (it != network_.datagrams.end())
			{
				received = std::move(it->data);
				network_.datagrams.erase(it);
			}
		}
		else if (connection_ != none)
		{
			received.swap(network_.connections[connection_].from_host.data);
		}
		return received;
	}

	/// Close the connection; the client must have sent on it
	void close ()
		requires (Transport::kind == transport::stream)
	{
		if (connection_ == none)
		{
			violation("client closes before connecting");
		}
		closed_by_client_ = true;
		network_.close(connection_);
	}

	/// Return true if the host closed the connection
	[[nodiscard]] bool closed () const noexcept
		requires (Transport::kind == transport::stream)
	{
		return connection_ != none && network_.connections[connection_].from_host.closed;
	}

private:

	static constexpr std::size_t none = (std::numeric_limits<std::size_t>::max)();

	network &network_;
	typename Transport::endpoint endpoint_;
	std::size_t connection_ = none;
	bool closed_by_client_ = false;
};

} // namespace turner::app_server_test
