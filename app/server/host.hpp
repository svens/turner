#pragma once

/**
 * \file app/server/host.hpp
 * Server host on pal/async
 */

#include <app/server/startup_config.hpp>
#include <app/server/static_config.hpp>
#include <app/common/command_line.hpp>
#include <turner/server/id.hpp>
#include <turner/server/server.hpp>
#include <pal/async/datagram_socket.hpp>
#include <pal/async/event_loop.hpp>
#include <pal/async/socket_acceptor.hpp>
#include <pal/async/stream_socket.hpp>
#include <pal/async/task.hpp>
#include <pal/async/task_pool.hpp>
#include <pal/intrusive_queue.hpp>
#include <pal/intrusive_stack.hpp>
#include <pal/net/ip/tcp.hpp>
#include <pal/net/ip/udp.hpp>
#include <array>
#include <atomic>
#include <cstddef>
#include <deque>
#include <optional>
#include <span>
#include <vector>

namespace turner::app_server
{

/// Single-threaded host: one event loop driving one server and its sockets. It is constructed, run and destroyed on one
/// thread. Nothing is allocated for received data after construction.
class host
{
public:

	/// Most TCP connections open at once
	static constexpr std::size_t max_connections = static_config::max_client_channels;

	/// Bind sockets of \a config. Throws \c std::system_error on failure.
	explicit host (const startup_config &config);

	/// Close every socket
	~host () noexcept;

	host (const host &) = delete;
	host &operator= (const host &) = delete;
	host (host &&) = delete;
	host &operator= (host &&) = delete;

	/// Return bound service endpoints
	[[nodiscard]] std::vector<app_common::service_endpoint> endpoints () const;

	/// Serve until \a stopped is true, which is checked periodically. Call at most once. Throws
	/// \c std::system_error if the event loop fails.
	void run (const std::atomic<bool> &stopped);

	/// Observations are not used
	void observe (const auto &) noexcept
	{
	}

private:

	using udp = pal::net::ip::udp;
	using tcp = pal::net::ip::tcp;

	using datagram_socket = pal::async::handle<udp::socket>;
	using stream_socket = pal::async::handle<tcp::socket>;
	using stream_acceptor = pal::async::handle<tcp::acceptor>;

	struct datagram_listener
	{
		std::optional<datagram_socket> socket;
		udp::endpoint local;
		pal::async::task_pool<
			static_config::datagram_tasks,
			static_config::datagram_offset + static_config::max_datagram_size
		> tasks{};
	};

	struct stream_listener
	{
		std::optional<stream_acceptor> acceptor;
		tcp::endpoint local;

		pal::intrusive_queue_hook<stream_listener> next{};
		using queue = pal::intrusive_queue<&stream_listener::next>;
	};

	struct connection
	{
		pal::async::task task{};
		std::optional<stream_socket> socket{};
		server::client_channel_id channel{};
		tcp::endpoint local{};
		tcp::endpoint remote{};

		struct
		{
			std::size_t begin = 0;
			std::size_t end = 0;
			std::array<std::byte, static_config::stream_buffer_size> buffer{};
		} receive{};

		struct
		{
			std::array<std::byte, static_config::stream_buffer_size> buffer{};
		} send{};

		pal::intrusive_stack_hook<connection> next{};
		using stack = pal::intrusive_stack<&connection::next>;

		void reset (stack &free_connections) noexcept;
	};

	// Outlives the loop, which may still hold a task waiting for accept retry
	std::array<connection, max_connections> connections_{};
	connection::stack free_connections_{};

	pal::async::event_loop loop_;
	std::deque<datagram_listener> datagram_listeners_{};
	std::deque<stream_listener> stream_listeners_{};
	stream_listener::queue waiting_listeners_{};
	server::server<host, static_config> server_{*this};

	void listen_datagram (const udp::endpoint &endpoint);
	void receive (datagram_listener &listener, pal::async::task_ptr &&task) noexcept;
	void serve (datagram_listener &listener, pal::async::task_ptr &&task, const udp::endpoint &remote) noexcept;
	auto on_receive (datagram_listener &listener) noexcept;
	auto on_reply (datagram_listener &listener) noexcept;

	void listen_stream (const tcp::endpoint &endpoint);
	void accept (stream_listener &listener) noexcept;
	void accept (stream_listener &listener, connection &connection) noexcept;
	auto on_accept (stream_listener &listener, connection &connection) noexcept;

	void open (connection &connection, tcp::socket &&socket, const tcp::endpoint &remote) noexcept;
	void receive (connection &connection) noexcept;
	void feed (connection &connection) noexcept;
	void send (connection &connection, std::span<const std::byte> data) noexcept;
	void close (connection &connection) noexcept;
	void release (connection &connection) noexcept;
	auto on_receive (connection &connection) noexcept;
	auto on_send (connection &connection) noexcept;
};

} // namespace turner::app_server
