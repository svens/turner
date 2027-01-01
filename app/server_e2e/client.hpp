#pragma once

/**
 * \file app/server_e2e/client.hpp
 * Blocking client
 */

#include <app/server_e2e/case.hpp>
#include <app/server_e2e/check.hpp>
#include <app/server_e2e/message.hpp>
#include <app/server_e2e/static_config.hpp>
#include <turner/error.hpp>
#include <turner/method.hpp>
#include <turner/simple_client/simple_client.hpp>
#include <turner/stun.hpp>
#include <turner/value.hpp>
#include <pal/async/datagram_socket.hpp>
#include <pal/async/event_loop.hpp>
#include <pal/async/stream_socket.hpp>
#include <pal/async/task.hpp>
#include <pal/net/ip/tcp.hpp>
#include <pal/net/ip/udp.hpp>
#include <pal/net/socket_option.hpp>
#include <pal/result.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <format>
#include <optional>
#include <source_location>
#include <span>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

namespace turner::app_server_e2e
{

/// Client of session protocol \a Protocol connected to the server of \a context over \a Transport. Its functions block
/// until done and fail the case at its deadline.
template <std::same_as<stun> Protocol, typename Transport>
class client
{
public:

	/// True over UDP, false over TCP
	static constexpr bool is_datagram = std::same_as<Transport, pal::net::ip::udp>;

	/// Connect to the server of \a context. What \a context refers to must outlive the client.
	explicit client (
		const context &context,
		const std::source_location &where = std::source_location::current())
		: context_{context}
	{
		open({context.server->address, context.server->port}, where);
	}

	~client () noexcept
	{
		close();
	}

	client (const client &) = delete;
	client &operator= (const client &) = delete;

	/// Close the socket
	void close () noexcept
	{
		socket_.reset();
		while (send_.pending || receive_.pending)
		{
			std::ignore = context_.loop.run_once();
		}
	}

	/// Close the connection with a reset
	void reset ()
		requires (!is_datagram)
	{
		value_of(require_socket().set_option(pal::net::linger{true, 0s}));
		close();
		context_.trace.event("reset");
	}

	/// Return local address of the socket
	[[nodiscard]] transport_address local_address () const
	{
		return value_of(require_socket().local_endpoint());
	}

	/// Send \a bytes as one datagram or one write
	void send (
		std::span<const std::byte> bytes,
		const std::source_location &where = std::source_location::current())
	{
		auto &socket = require_socket();
		context_.trace.sent(bytes);
		std::vector<std::byte> data{bytes.begin(), bytes.end()};
		send_.task.span(data);
		run<typename socket_type::send_result>(where, send_, [&](auto &&task, auto handler)
		{
			socket.start_send(std::forward<decltype(task)>(task), handler);
		});
	}

	/// Return next datagram or next STUN message of the stream, valid until next call. Fails with:
	/// - std::errc::timed_out if there is none by \a until
	/// - std::errc::connection_reset if the server closed the connection
	/// - other errors of the socket and of Protocol::parse()
	[[nodiscard]] pal::result<std::span<std::byte>> receive (pal::async::event_loop::clock::time_point until)
	{
		auto received = receive_until(until);
		if (!received && received.error() == std::errc::timed_out)
		{
			context_.trace.event("timeout");
		}
		return received;
	}

	/// Send \a request and return its response. \see receive_response()
	[[nodiscard]] pal::result<std::span<std::byte>> exchange (const message<Protocol> &request)
	{
		send(request.bytes);
		return receive_response(request);
	}

	/// Return response to \a request sent earlier, valid until next call. The request is retransmitted over UDP,
	/// and further responses to requests of earlier calls are skipped. Fails the case if any other message arrives.
	[[nodiscard]] pal::result<std::span<std::byte>> receive_response (const message<Protocol> &request)
	{
		requests_.push_back(request.id);
		using clock = pal::async::event_loop::clock;
		auto timeout = static_config::retransmit_timeout;
		while (true)
		{
			const auto until = is_datagram
				? (std::min)(clock::now() + timeout, context_.deadline)
				: context_.deadline
			;
			auto received = receive_until(until);
			if (!received)
			{
				const auto is_timeout = received.error() == std::errc::timed_out;
				if (!is_timeout || until == context_.deadline)
				{
					if (is_timeout)
					{
						context_.trace.event("timeout");
					}
					return received;
				}
				timeout *= 2;
				context_.trace.event("timeout, retransmit");
				send(request.bytes);
				continue;
			}
			const auto response = value_of(Protocol::parse(*received, received->size()));
			if (response.transaction_id() == request.id)
			{
				return received;
			}
			check(
				std::ranges::contains(requests_, response.transaction_id()),
				"response without request"
			);
		}
	}

	/// Send \a content as request and return its success response, or errors of exchange() and
	/// simple_client::expect()
	template <typename Request>
	[[nodiscard]] auto request (const Request &content = {})
		-> pal::result<typename Request::method_type::success>
	{
		using success = typename Request::method_type::success;
		const auto id = make_transaction_id<Protocol>();
		std::array<std::byte, 512> buffer{};
		const auto bytes = value_of(protocol_.make(id, buffer, content));
		return exchange({.id = id, .bytes = {bytes.begin(), bytes.end()}}).and_then([&](auto response)
		{
			return protocol_.template expect<success>(id, response);
		});
	}

private:

	using socket_type = pal::async::handle<typename Transport::socket>;

	struct operation
	{
		pal::async::task task{};
		bool pending = false;
		std::error_code error{};
	};

	const context context_;
	std::optional<socket_type> socket_{};
	simple_client::simple_client<Protocol> protocol_{};
	std::vector<typename Protocol::transaction_id> requests_{};
	operation send_{};
	operation receive_{};

	struct
	{
		std::size_t begin = 0;
		std::size_t end = 0;
		std::array<std::byte, 4096> buffer{};
	} received_{};

	void open (const typename Transport::endpoint &server, const std::source_location &where)
	{
		if constexpr (is_datagram)
		{
			auto socket = value_of(pal::net::make_datagram_socket(server.protocol()));
			value_of(socket.connect(server));
			socket_.emplace(value_of(context_.loop.make_handle(std::move(socket))));
		}
		else
		{
			auto socket = value_of(pal::net::make_stream_socket(server.protocol()));
			value_of(socket.set_option(pal::net::ip::tcp::no_delay{true}));
			auto &connecting = socket_.emplace(value_of(context_.loop.make_handle(std::move(socket))));
			run<typename socket_type::connect_result>(where, send_, [&](auto &&task, auto handler)
			{
				connecting.start_connect(std::forward<decltype(task)>(task), server, handler);
			});
		}
		if (context_.trace.is_enabled())
		{
			context_.trace.event(std::format("connect {} -> {}", to_text(local_address()), server));
		}
	}

	auto &require_socket (this auto &self)
	{
		if (!self.socket_)
		{
			throw failure{"socket is closed"};
		}
		return *self.socket_;
	}

	template <typename Result, typename Start>
	static void begin (operation &operation, Start start) noexcept
	{
		operation.pending = true;
		start(operation.task.borrow(), [&operation](
			pal::async::task_ptr &&,
			pal::result<Result> &&result) noexcept
		{
			operation.pending = false;
			operation.error = result ? std::error_code{} : result.error();
		});
	}

	template <typename Result, typename Start>
	void run (const std::source_location &where, operation &operation, Start start)
	{
		try
		{
			begin<Result>(operation, start);
			if (!context_.run_until(context_.deadline, [&] { return !operation.pending; }))
			{
				context_.trace.event("timeout");
				throw failure{"timed out", where};
			}
			if (operation.error)
			{
				throw failure{to_text(operation.error), where};
			}
		}
		catch (...)
		{
			close();
			throw;
		}
	}

	pal::result<std::span<std::byte>> receive_until (pal::async::event_loop::clock::time_point until)
	{
		auto &[begin, end, buffer] = received_;
		if constexpr (is_datagram)
		{
			end = 0;
			return receive_some(until).transform([&]
			{
				return traced(std::span{buffer}.first(end));
			});
		}
		else
		{
			std::ranges::copy(std::span{buffer}.subspan(begin, end - begin), buffer.begin());
			end -= std::exchange(begin, 0);
			while (true)
			{
				const auto message = Protocol::parse(buffer, end);
				if (message)
				{
					begin = message->size();
					return traced(std::span{buffer}.first(begin));
				}
				if (message.error() != errc::incomplete)
				{
					traced(std::span{buffer}.first(end));
					return pal::unexpected{message.error()};
				}
				if (auto r = receive_some(until); !r)
				{
					if (end != 0)
					{
						traced(std::span{buffer}.first(end));
					}
					return pal::unexpected{r.error()};
				}
			}
		}
	}

	// A receive that times out stays pending and is continued by the next call
	pal::result<void> receive_some (pal::async::event_loop::clock::time_point until)
	{
		if (!receive_.pending)
		{
			auto &socket = require_socket();
			receive_.task.span(std::span{received_.buffer}.subspan(received_.end));
			begin<typename socket_type::receive_result>(receive_, [&](auto &&task, auto handler)
			{
				socket.start_receive(std::forward<decltype(task)>(task), handler);
			});
		}
		if (!context_.run_until(until, [&] { return !receive_.pending; }))
		{
			return pal::make_unexpected(std::errc::timed_out);
		}
		if (receive_.error)
		{
			context_.trace.event(to_text(receive_.error));
			return pal::unexpected{receive_.error};
		}
		const auto size = receive_.task.span().size();
		if (!is_datagram && size == 0)
		{
			context_.trace.event("closed by server");
			return pal::make_unexpected(std::errc::connection_reset);
		}
		received_.end += size;
		return {};
	}

	std::span<std::byte> traced (std::span<std::byte> bytes) const
	{
		context_.trace.received(bytes);
		return bytes;
	}
};

} // namespace turner::app_server_e2e
