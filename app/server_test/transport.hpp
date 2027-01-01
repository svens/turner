#pragma once

/**
 * \file app/server_test/transport.hpp
 * Transports a client reaches the host over
 */

#include <turner/session.hpp>
#include <pal/net/ip/address_v4.hpp>
#include <pal/net/ip/address_v6.hpp>
#include <pal/net/ip/port_type.hpp>
#include <pal/net/ip/tcp.hpp>
#include <pal/net/ip/udp.hpp>
#include <concepts>

namespace turner::app_server_test
{

/// Transport over \a Protocol on loopback address of type \a Address
template <typename Protocol, typename Address>
struct basic_transport
{
	/// Datagram over UDP, stream otherwise
	static constexpr turner::transport kind = std::same_as<Protocol, pal::net::ip::udp>
		? turner::transport::datagram
		: turner::transport::stream
	;

	/// Port the host serves this transport on: STUN for datagrams, HTTPS for streams
	static constexpr pal::net::ip::port_type service_port = kind == turner::transport::datagram
		? pal::net::ip::port_type::stun
		: pal::net::ip::port_type::https
	;

	/// Endpoint type
	using endpoint = typename Protocol::endpoint;

	/// Return loopback endpoint of this transport's address family at \a port
	static constexpr endpoint loopback (pal::net::ip::port_type port) noexcept
	{
		return {Address::loopback, port};
	}

	/// Return endpoint the host serves this transport on
	static constexpr endpoint service_endpoint () noexcept
	{
		return loopback(service_port);
	}
};

/// UDP over IPv4
using udp_v4 = basic_transport<pal::net::ip::udp, pal::net::ip::address_v4>;

/// UDP over IPv6
using udp_v6 = basic_transport<pal::net::ip::udp, pal::net::ip::address_v6>;

/// TCP over IPv4
using tcp_v4 = basic_transport<pal::net::ip::tcp, pal::net::ip::address_v4>;

/// TCP over IPv6
using tcp_v6 = basic_transport<pal::net::ip::tcp, pal::net::ip::address_v6>;

} // namespace turner::app_server_test
