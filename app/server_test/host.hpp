#pragma once

/**
 * \file app/server_test/host.hpp
 * Fake host
 */

#include <app/server_test/recording.hpp>
#include <app/server_test/server.hpp>
#include <app/server_test/static_config.hpp>
#include <turner/server/event.hpp>

namespace turner::server_test
{

/// Host owning the server and the current time, and recording server actions
class host
{
public:

	/// Construct host at the fake clock's epoch
	host () noexcept = default;

	host (const host &) = delete;
	host &operator= (const host &) = delete;
	host (host &&) = delete;
	host &operator= (host &&) = delete;

	/// Deliver \a input to the server's service datagram input and return its recorded action
	const server::service_datagram::action &deliver (const server::service_datagram &input);

	/// Recorded actions of service datagram inputs
	recording<server::service_datagram> service_datagram_actions{};

private:

	clock::time_point now_{};
	server::server<host, static_config> server_{*this};
};

} // namespace turner::server_test
