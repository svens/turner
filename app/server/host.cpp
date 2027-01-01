#include <app/server/host.hpp>
#include <turner/server/event.hpp>
#include <turner/session.hpp>
#include <pal/net/ip/socket_option.hpp>
#include <pal/net/socket_option.hpp>
#include <pal/result.hpp>
#include <pal/version.hpp>
#include <algorithm>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace turner::app_server
{

namespace
{

using pal::or_throw;
using pal::async::task_ptr;

template <typename Socket, typename Endpoint>
void configure (Socket &socket, const Endpoint &endpoint)
{
	if (endpoint.address().is_v6())
	{
		socket.set_option(pal::net::ip::v6_only{true}) | or_throw("v6_only {}", endpoint);
	}
	if constexpr (std::is_same_v<Socket, pal::net::ip::tcp::acceptor>)
	{
		socket.set_option(pal::net::ip::tcp::no_delay{true}) | or_throw("no_delay {}", endpoint);
		if constexpr (pal::os != pal::os_type::windows)
		{
			socket.set_option(pal::net::reuse_address{true}) | or_throw("reuse_address {}", endpoint);
		}
	}
}

template <typename T>
T &opened (std::optional<T> &handle) noexcept
{
	// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
	return *handle;
}

std::span<std::byte> as_mutable (std::span<const std::byte> data) noexcept
{
	return {const_cast<std::byte *>(data.data()), data.size()};
}

} // namespace

host::host (const startup_config &config)
	: loop_{pal::async::make_loop() | or_throw("event loop")}
{
	for (auto &connection: connections_)
	{
		free_connections_.push(connection);
	}
	for (const auto &address: config.addresses)
	{
		listen_datagram({address, config.udp_port});
		listen_stream({address, config.tcp_port});
	}
}

host::~host () noexcept
{
	for (auto &listener: datagram_listeners_)
	{
		listener.socket.reset();
	}
	for (auto &listener: stream_listeners_)
	{
		listener.acceptor.reset();
	}
	for (auto &connection: connections_)
	{
		connection.socket.reset();
	}
	std::ignore = loop_.settle();
}

void host::listen_datagram (const udp::endpoint &endpoint)
{
	auto socket = pal::net::make_datagram_socket(endpoint.protocol()) | or_throw("udp {}", endpoint);
	configure(socket, endpoint);
	const auto local = socket.bind(endpoint)
		.and_then([&] { return socket.local_endpoint(); })
		| or_throw("udp {}", endpoint);
	datagram_listeners_.emplace_back(
		loop_.make_handle(std::move(socket)) | or_throw("udp {}", endpoint),
		local
	);
}

void host::listen_stream (const tcp::endpoint &endpoint)
{
	auto acceptor = pal::net::make_socket_acceptor(endpoint.protocol()) | or_throw("tcp {}", endpoint);
	configure(acceptor, endpoint);
	const auto local = acceptor.bind(endpoint)
		.and_then([&] { return acceptor.listen(); })
		.and_then([&] { return acceptor.local_endpoint(); })
		| or_throw("tcp {}", endpoint);
	stream_listeners_.emplace_back(
		loop_.make_handle(std::move(acceptor)) | or_throw("tcp {}", endpoint),
		local
	);
}

std::vector<app_common::service_endpoint> host::endpoints () const
{
	std::vector<app_common::service_endpoint> result;
	result.reserve(datagram_listeners_.size() + stream_listeners_.size());
	for (const auto &listener: datagram_listeners_)
	{
		result.emplace_back(transport::datagram, listener.local.address(), listener.local.port());
	}
	for (const auto &listener: stream_listeners_)
	{
		result.emplace_back(transport::stream, listener.local.address(), listener.local.port());
	}
	return result;
}

void host::run (const std::atomic<bool> &stopped)
{
	for (auto &listener: datagram_listeners_)
	{
		while (auto task = listener.tasks.try_acquire())
		{
			receive(listener, std::move(task));
		}
	}

	for (auto &listener: stream_listeners_)
	{
		accept(listener);
	}

	while (!stopped)
	{
		std::ignore = loop_.run_for(static_config::stop_check_interval) | or_throw("event loop");
	}
}

auto host::on_receive (datagram_listener &listener) noexcept
{
	return [this, &listener](task_ptr &&task, pal::result<datagram_socket::receive_from_result> &&result) noexcept
	{
		if (result && !result->truncated)
		{
			serve(listener, std::move(task), result->endpoint);
		}
		else if (result || result.error() != std::errc::operation_canceled) // LCOV_EXCL_BR_LINE
		{
			receive(listener, std::move(task));
		}
	};
}

void host::receive (datagram_listener &listener, task_ptr &&task) noexcept
{
	listener.tasks.reset_span(*task);
	task->span(task->span().subspan(static_config::datagram_offset));
	opened(listener.socket).start_receive_from(std::move(task), on_receive(listener));
}

auto host::on_reply (datagram_listener &listener) noexcept
{
	return [this, &listener](task_ptr &&task, pal::result<datagram_socket::send_to_result> &&result) noexcept
	{
		if (result || result.error() != std::errc::operation_canceled) // LCOV_EXCL_BR_LINE
		{
			receive(listener, std::move(task));
		}
	};
}

void host::serve (
	datagram_listener &listener,
	task_ptr &&task,
	const udp::endpoint &remote) noexcept
{
	const auto payload = task->span();
	listener.tasks.reset_span(*task);
	const auto buffer = task->span();
	const auto result = server_.on(loop_.now(), server::service_datagram
	{
		.local = listener.local,
		.remote = remote,
		.buffer = buffer,
		.payload = payload,
	});

	const auto *reply = std::get_if<server::reply>(&result.action);
	if (reply == nullptr)
	{
		receive(listener, std::move(task));
		return;
	}

	task->span(as_mutable(reply->data));
	opened(listener.socket).start_reply(std::move(task), on_reply(listener));
}

void host::accept (stream_listener &listener) noexcept
{
	if (auto *connection = free_connections_.try_pop())
	{
		accept(listener, *connection);
	}
	else
	{
		waiting_listeners_.push(listener);
	}
}

auto host::on_accept (stream_listener &listener, connection &connection) noexcept
{
	return [this, &listener, &connection](
		task_ptr &&task,
		pal::result<stream_acceptor::accept_result> &&result) noexcept
	{
		if (result)
		{
			open(connection, std::move(result->socket), result->remote_endpoint);
			accept(listener);
		}
		else if (result.error() != std::errc::operation_canceled)
		{
			// Out of descriptors or memory: defer, immediate retry could fail again and spin
			loop_.post_after(
				std::move(task),
				static_config::accept_retry_delay,
				[this, &listener, &connection](task_ptr &&) noexcept
				{
					accept(listener, connection);
				}
			);
		}
	};
}

void host::accept (stream_listener &listener, connection &connection) noexcept
{
	connection.task.span(connection.receive.buffer);
	opened(listener.acceptor).start_accept(connection.task.borrow(), on_accept(listener, connection));
}

void host::open (connection &connection, tcp::socket &&socket, const tcp::endpoint &remote) noexcept
{
	const auto local = socket.local_endpoint();
	auto handle = loop_.make_handle(std::move(socket));
	// LCOV_EXCL_START
	if (!local || !handle)
	{
		release(connection);
		return;
	}
	// LCOV_EXCL_STOP

	connection.socket = std::move(*handle);
	connection.local = *local;
	connection.remote = remote;
	receive(connection);
}

auto host::on_receive (connection &connection) noexcept
{
	return [this, &connection](task_ptr &&task, pal::result<stream_socket::receive_result> &&result) noexcept
	{
		if (!result && result.error() == std::errc::operation_canceled)
		{
			return;
		}

		if (!result || task->span().empty())
		{
			close(connection);
			return;
		}

		connection.receive.end += task->span().size();
		feed(connection);
	};
}

void host::receive (connection &connection) noexcept
{
	connection.task.span(std::span{connection.receive.buffer}.subspan(connection.receive.end));
	opened(connection.socket).start_receive(connection.task.borrow(), on_receive(connection));
}

void host::feed (connection &connection) noexcept
{
	if (connection.channel == server::client_channel_id{})
	{
		const auto result = server_.on(loop_.now(), server::service_stream_opened
		{
			.local = connection.local,
			.remote = connection.remote,
		});

		const auto *accept = std::get_if<server::service_stream_opened::accept>(&result.action);
		if (accept == nullptr)
		{
			release(connection);
			return;
		}

		connection.channel = accept->channel;
	}

	auto &[begin, end, buffer] = connection.receive;
	while (begin != end)
	{
		const auto unit = std::span{buffer}.subspan(begin, end - begin);
		const auto result = server_.on(loop_.now(), server::service_stream_data
		{
			.channel = connection.channel,
			.received = unit,
			.response = connection.send.buffer,
		});

		if (std::holds_alternative<server::close>(result.action))
		{
			release(connection);
			return;
		}

		if (const auto *more = std::get_if<server::service_stream_data::need_more>(&result.size))
		{
			if (more->total_size > buffer.size())
			{
				close(connection);
				return;
			}

			if (begin + more->total_size > buffer.size())
			{
				std::ranges::copy(unit, buffer.begin());
				begin = 0;
				end = unit.size();
			}

			receive(connection);
			return;
		}

		begin += std::get_if<server::service_stream_data::consumed>(&result.size)->size;
		if (const auto *reply = std::get_if<server::reply>(&result.action))
		{
			send(connection, reply->data);
			return;
		}
	}

	begin = end = 0;
	receive(connection);
}

auto host::on_send (connection &connection) noexcept
{
	return [this, &connection](task_ptr &&, pal::result<stream_socket::send_result> &&result) noexcept
	{
		if (result)
		{
			feed(connection);
		}
		else if (result.error() != std::errc::operation_canceled) // LCOV_EXCL_BR_LINE
		{
			close(connection);
		}
	};
}

void host::send (connection &connection, std::span<const std::byte> data) noexcept
{
	connection.task.span(as_mutable(data));
	opened(connection.socket).start_send(connection.task.borrow(), on_send(connection));
}

void host::close (connection &connection) noexcept
{
	if (connection.channel != server::client_channel_id{})
	{
		server_.on(loop_.now(), server::service_stream_closed{.channel = connection.channel});
	}
	release(connection);
}

void host::connection::reset (stack &free_connections) noexcept
{
	socket.reset();
	channel = {};
	receive.begin = receive.end = 0;
	free_connections.push(*this);
}

void host::release (connection &connection) noexcept
{
	connection.reset(free_connections_);
	if (auto *listener = waiting_listeners_.try_pop())
	{
		accept(*listener);
	}
}

} // namespace turner::app_server
