#pragma once

/**
 * \file app/server_test/host.hpp
 * Fake host
 */

#include <app/server_test/network.hpp>
#include <app/server_test/recording.hpp>
#include <app/server_test/server.hpp>
#include <app/server_test/static_config.hpp>
#include <turner/server/event.hpp>
#include <turner/server/host.hpp>
#include <turner/server/id.hpp>
#include <array>
#include <cstddef>
#include <vector>

namespace turner::server_test
{

/// Host owning the server and the current time, serving the service endpoints of all transports on \a network
class host
{
public:

	/// Construct host on \a network at the fake clock's epoch
	explicit host (network &network) noexcept
		: network_{network}
	{
	}

	host (const host &) = delete;
	host &operator= (const host &) = delete;
	host (host &&) = delete;
	host &operator= (host &&) = delete;

	/// Push every item the host has not seen on the network to the server as an input, in sequence order, and carry
	/// out the returned actions
	void run ();

	/// Clear every recording
	void clear_recordings () noexcept;

	/// Hook: the server closes client channel of \a request
	void hook (const server::client_channel_close &request) noexcept;

	/// Live client channels, indexed by id index; a default id marks a free slot
	std::array<server::client_channel_id, static_config::max_client_channels> client_channels{};

	/// Recorded results of service datagram inputs
	recording<server::service_datagram> service_datagram_results{};

	/// Recorded results of service stream opened inputs
	recording<server::service_stream_opened> service_stream_opened_results{};

	/// Recorded results of service stream data inputs
	recording<server::service_stream_data> service_stream_data_results{};

	/// Client channels of service stream closed inputs, oldest first
	std::vector<server::client_channel_id> service_stream_closed_inputs{};

	/// Recorded calls of the client channel close hook, oldest first
	std::vector<server::client_channel_id> client_channel_close_calls{};

private:

	network &network_;
	clock::time_point now_{};
	std::size_t inputs_ = 0;
	std::array<server::client_channel_id, static_config::max_client_channels> input_close_calls_{};
	std::size_t input_close_call_count_ = 0;
	std::vector<server::client_channel_id> connection_channels_{};
	std::array<std::size_t, static_config::max_client_channels> channel_connections_{};
	std::vector<network::bytes> action_bytes_{};
	server::server<host, static_config> server_{*this};

	void on (const network::datagram_arrived &event);
	void on (const network::stream_bytes_arrived &event);
	void on (const network::stream_closed &event);
	void feed (std::size_t index);
	template <typename Result>
	void record (std::vector<Result> &recording, Result result);
	void after_input ();
	void apply_closes ();
	void release (server::client_channel_id channel);
	server::client_channel_id &channel_of (std::size_t index);
};

} // namespace turner::server_test
