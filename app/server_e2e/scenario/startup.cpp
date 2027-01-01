#include <app/server/static_config.hpp>
#include <app/server_e2e/case.hpp>
#include <app/server_e2e/check.hpp>
#include <app/server_e2e/client.hpp>
#include <app/server_e2e/message.hpp>
#include <app/server_e2e/process.hpp>
#include <app/server_e2e/server.hpp>
#include <app/server_e2e/trace.hpp>
#include <app/common/process.hpp>
#include <turner/session.hpp>
#include <turner/stun.hpp>
#include <pal/async/event_loop.hpp>
#include <pal/net/ip/address_v4.hpp>
#include <pal/net/ip/tcp.hpp>
#include <pal/version.hpp>
#include <array>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdlib>
#include <deque>
#include <format>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace turner::app_server_e2e
{

namespace
{

using pal::net::ip::tcp;
using clock = pal::async::event_loop::clock;

void check_run (std::vector<std::string> args, std::string_view first_line, int expected_code)
{
	args.emplace_back("--stop-on-stdin-close");
	process server{make_command(std::move(args)), process::capture::output_and_error};
	const auto line = server.read_line();
	check(line.starts_with(first_line), std::format("got '{}', expected '{}'", line, first_line));
	check_exit(server, expected_code);
}

std::vector<std::string> with_descriptor_limit (
	std::string_view option,
	std::size_t limit,
	std::vector<std::string> command)
{
	if constexpr (pal::os != pal::os_type::windows)
	{
		const auto script = std::format("ulimit {} {} && exec \"$0\" \"$@\"", option, limit);
		command.insert(command.begin(), {"/bin/sh", "-c", script});
	}
	return command;
}

#if defined(__SANITIZE_ADDRESS__) && !defined(__clang__)
constexpr bool sanitizer_needs_descriptors = true;
#else
constexpr bool sanitizer_needs_descriptors = false;
#endif

constexpr bool has_descriptor_limit = pal::os != pal::os_type::windows && !sanitizer_needs_descriptors;

} // namespace

static test_case help ()
{
	constexpr auto run = [](const context &)
	{
		check_run({"--help"}, "usage: turner-server ", EXIT_SUCCESS);
	};
	return
	{
		.name = __func__,
		.process = run,
	};
}
template struct add_case<help>;

static test_case invalid_arguments ()
{
	constexpr auto run = [](const context &)
	{
		check_run({}, "turner-server: --listen is required", EXIT_FAILURE);
		check_run({"--listen=host"}, "turner-server: --listen: invalid address 'host'", EXIT_FAILURE);
		check_run({"--udp-port=65536"}, "turner-server: --udp-port: invalid number '65536'", EXIT_FAILURE);
		check_run({"--unknown=1"}, "turner-server: unknown argument '--unknown'", EXIT_FAILURE);
		check_run({"unknown"}, "turner-server: unknown argument 'unknown'", EXIT_FAILURE);
	};
	return
	{
		.name = __func__,
		.process = run,
	};
}
template struct add_case<invalid_arguments>;

static test_case port_in_use ()
{
	constexpr auto run = [](const context &)
	{
		const tcp::endpoint any{pal::net::ip::address_v4::loopback, pal::net::ip::port_type{0}};
		const auto acceptor = value_of(pal::net::make_socket_acceptor(any.protocol(), any));
		const auto endpoint = value_of(acceptor.local_endpoint());
		check_run(
			{"--listen=127.0.0.1", "--udp-port=0", std::format("--tcp-port={}", endpoint.port())},
			std::format("turner-server: tcp {}: ", endpoint),
			EXIT_FAILURE
		);
	};
	return
	{
		.name = __func__,
		.process = run,
	};
}
template struct add_case<port_in_use>;

static test_case stop_on_signal ()
{
	constexpr auto run = [](const context &)
	{
		if constexpr (pal::os != pal::os_type::windows)
		{
			const auto command = make_command({"--listen=127.0.0.1", "--udp-port=0", "--tcp-port=0"});
			std::array<process, 2> servers{process{command}, process{command}};
			for (const auto &server: servers)
			{
				std::ignore = server.read_line();
				std::ignore = server.read_line();
			}

			servers[0].signal(SIGINT);
			servers[1].signal(SIGTERM);
			for (const auto &server: servers)
			{
				check_exit(server);
			}
		}
	};
	return
	{
		.name = __func__,
		.process = pal::os == pal::os_type::windows ? nullptr : +run,
	};
}
template struct add_case<stop_on_signal>;

static test_case connection_limit ()
{
	constexpr auto run = [](const context &context)
	{
		constexpr std::size_t limit = app_server::static_config::max_client_channels;
		app_common::this_process::raise_descriptor_limit(limit + 1024);

		process server{with_descriptor_limit("-Sn", 256, make_command(
			{"--listen=127.0.0.1", "--listen=::1", "--udp-port=0", "--tcp-port=0", "--stop-on-stdin-close"}
		))};
		const auto endpoints = read_endpoints(server, 4);

		trace no_trace{false};
		const app_server_e2e::context v4
		{
			.server = find_server(endpoints, transport::stream, true),
			.child_mode = context.child_mode,
			.trace = no_trace,
			.loop = context.loop,
			.deadline = context.deadline,
		};
		const auto v6 = v4.with_server(*find_server(endpoints, transport::stream, false));
		const auto request = make_message<stun>(stun::binding::request{});

		std::deque<client<stun, tcp>> clients;
		while (clients.size() < limit)
		{
			auto &client = clients.emplace_back(clients.size() % 2 == 0 ? v4 : v6);
			client.send(request.bytes);
			value_of(client.receive(context.deadline));
		}

		client<stun, tcp> first_v4{v4};
		client<stun, tcp> second_v4{v4};
		client<stun, tcp> first_v6{v6};
		for (auto *client: {&first_v4, &second_v4, &first_v6})
		{
			client->send(request.bytes);
			check_error(client->receive(clock::now() + 50ms), std::errc::timed_out);
		}

		clients.pop_front();
		value_of(first_v4.receive(context.deadline));

		first_v4.reset();
		value_of(first_v6.receive(context.deadline));
		check_error(second_v4.receive(clock::now() + 50ms), std::errc::timed_out);

		first_v6.reset();
		value_of(second_v4.receive(context.deadline));

		for (auto &client: clients)
		{
			client.reset();
		}
		server.close_input();
		check_exit(server);
	};
	return
	{
		.name = __func__,
		.process = run,
		.is_long = true,
	};
}
template struct add_case<connection_limit>;

static test_case descriptor_limit ()
{
	constexpr auto run = [](const context &context)
	{
		constexpr std::size_t limit = 24;
		process server{with_descriptor_limit("-n", limit, make_command(
			{"--listen=127.0.0.1", "--udp-port=0", "--tcp-port=0", "--stop-on-stdin-close"}
		))};
		const auto endpoints = read_endpoints(server, 2);

		const auto server_context = context.with_server(*find_server(endpoints, transport::stream, true));
		const auto request = make_message<stun>(stun::binding::request{});

		std::deque<client<stun, tcp>> clients;
		const auto connect = [&]
		{
			try
			{
				auto &client = clients.emplace_back(server_context);
				client.send(request.bytes);
				return client.receive(clock::now() + 500ms).has_value();
			}
			catch (const failure &)
			{
				return false;
			}
		};

		while (connect())
		{
			check(clients.size() < limit, "descriptor limit has no effect");
		}

		clients.clear();
		while (!connect())
		{
			check(clock::now() < context.deadline, "no client is served after others closed");
		}

		clients.clear();
		server.close_input();
		check_exit(server);
	};
	return
	{
		.name = __func__,
		.process = has_descriptor_limit ? +run : nullptr,
	};
}
template struct add_case<descriptor_limit>;

} // namespace turner::app_server_e2e
