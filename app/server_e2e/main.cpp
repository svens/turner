#include <app/common/command_line.hpp>
#include <app/server_e2e/case.hpp>
#include <app/server_e2e/check.hpp>
#include <app/server_e2e/client.hpp>
#include <app/server_e2e/driver.hpp>
#include <app/server_e2e/process.hpp>
#include <app/server_e2e/server.hpp>
#include <app/server_e2e/static_config.hpp>
#include <app/server_e2e/watchdog.hpp>
#include <pal/async/event_loop.hpp>
#include <pal/net/ip/tcp.hpp>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <exception>
#include <format>
#include <optional>
#include <print>
#include <random>
#include <regex>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace
{

using namespace turner::app_common;
using namespace turner::app_server_e2e;

constexpr std::string_view usage =
	"usage: turner-server_e2e [options] [filter...]\n"
	"\n"
	"Runs cases whose name matches every filter: a regular expression that matches any part of the\n"
	"name. Without --server, starts turner-server and runs against it.\n"
	"\n"
	"  --server=<uri>  server to run against, e.g. \"stun:192.0.2.1:3478?transport=tcp\",\n"
	"                  repeatable: one per transport and address family\n"
	"  --jobs=<n>      most cases run at once (default: number of CPUs)\n"
	"  --seed=<n>      seed of the order (default: random)\n"
	"  --quick         leave out long cases\n"
	"  --verbose       show passed cases too\n"
	"  --trace         show events and messages of every shown case\n"
	"  --list          show names of matching cases\n"
	"  --help          show this text\n"
;

std::regex to_filter (std::string_view value)
{
	try
	{
		return std::regex{value.begin(), value.end()};
	}
	catch (const std::regex_error &)
	{
		throw std::runtime_error(std::format("invalid filter '{}'", value));
	}
}

struct options
{
	std::string program = "turner-server_e2e";
	std::vector<service_endpoint> servers{};
	std::vector<std::regex> filters{};
	std::size_t jobs = (std::max)(1u, std::thread::hardware_concurrency());
	std::uint32_t seed = std::random_device{}();
	bool quick = false;
	bool verbose = false;
	bool trace = false;
	bool list = false;
	bool help = false;

	static options parse (std::span<const char *const> args);
};

options options::parse (std::span<const char *const> args)
{
	options result;
	if (!args.empty())
	{
		result.program = args.front();
	}
	parse_command_line(args, [&](std::string_view name, std::string_view value)
	{
		if (name.empty())
		{
			result.filters.push_back(to_filter(value));
		}
		else if (name == "--server")
		{
			result.servers.push_back(to_service_endpoint(name, value));
		}
		else if (name == "--jobs")
		{
			const auto jobs = to_integer<std::size_t>(name, value);
			result.jobs = (std::max)(std::size_t{1}, jobs);
		}
		else if (name == "--seed")
		{
			result.seed = to_integer<std::uint32_t>(name, value);
		}
		else if (name == "--quick")
		{
			result.quick = true;
		}
		else if (name == "--verbose")
		{
			result.verbose = true;
		}
		else if (name == "--trace")
		{
			result.trace = true;
		}
		else if (name == "--list")
		{
			result.list = true;
		}
		else if (name == "--help")
		{
			result.help = true;
		}
		else
		{
			throw std::runtime_error(std::format("unknown option '{}'", name));
		}
	});
	return result;
}

// Stops the child while it has open connections
void check_stop (process &server, std::span<const service_endpoint> endpoints)
{
	auto loop = value_of(pal::async::make_loop());
	trace trace{false};
	const context context
	{
		.server = nullptr,
		.child_mode = true,
		.trace = trace,
		.loop = loop,
		.deadline = pal::async::event_loop::clock::now() + static_config::case_timeout,
	};
	std::deque<client<turner::stun, pal::net::ip::tcp>> clients;
	for (const auto &endpoint: endpoints)
	{
		if (endpoint.transport == turner::transport::stream)
		{
			auto &client = clients.emplace_back(context.with_server(endpoint));
			value_of(client.request<turner::stun::binding::request>());
		}
	}
	server.close_input();
	check_exit(server);
}

void print_rerun (const options &options, std::span<const std::string> failed)
{
	std::string names;
	for (const auto &name: failed)
	{
		names += (names.empty() ? "" : "|") + name;
	}
	std::print("rerun: {} --trace \"^({})$\"", options.program, names);
	for (const auto &server: options.servers)
	{
		std::print(" \"--server={}\"", to_uri(server));
	}
	std::println("");
}

bool run (const options &options)
{
	const auto child_mode = options.servers.empty();
	auto cases = select_cases(options.filters, child_mode);
	if (options.quick)
	{
		std::erase_if(cases, [](const auto &selected) { return selected.is_long; });
	}
	if (cases.empty())
	{
		throw std::runtime_error("no case matches");
	}

	if (options.list)
	{
		for (const auto &selected: cases)
		{
			std::println("{}", selected.name);
		}
		return true;
	}

	const auto total = select_cases({}, true).size();
	const auto jobs = (std::min)(options.jobs, cases.size());
	std::println("running {} of {} cases, up to {} at once, seed {}\n", cases.size(), total, jobs, options.seed);

	const run_options run_options
	{
		.jobs = jobs,
		.seed = options.seed,
		.child_mode = child_mode,
		.verbose = options.verbose,
		.trace = options.trace,
	};
	std::optional<process> child;
	watchdog watchdog{[&child]
	{
		if (child)
		{
			child->kill();
		}
	}};

	auto servers = options.servers;
	if (child_mode)
	{
		const std::vector<std::string> addresses{"127.0.0.1", "::1"};
		std::vector<std::string> args{"--udp-port=0", "--tcp-port=0", "--stop-on-stdin-close"};
		for (const auto &address: addresses)
		{
			args.push_back("--listen=" + address);
		}

		child.emplace(make_command(args));
		servers = watchdog.guard(static_config::process_watchdog_timeout, [&]
		{
			return read_endpoints(*child, 2 * addresses.size());
		}, []
		{
			print_stuck("turner-server start", static_config::process_watchdog_timeout);
		});
	}

	const auto failed = run_cases(std::move(cases), servers, run_options, watchdog);
	if (!failed.empty())
	{
		print_rerun(options, failed);
	}

	if (child)
	{
		watchdog.guard(static_config::process_watchdog_timeout, [&]
		{
			check_stop(*child, servers);
		}, []
		{
			print_stuck("turner-server exit", static_config::process_watchdog_timeout);
		});
	}

	return failed.empty();
}

} // namespace

int main (int argc, char *argv[])
{
	try
	{
		const auto options = options::parse({argv, static_cast<std::size_t>(argc)});
		if (options.help)
		{
			std::print("{}", usage);
			return EXIT_SUCCESS;
		}
		return run(options) ? EXIT_SUCCESS : EXIT_FAILURE;
	}
	catch (const std::exception &e)
	{
		std::fprintf(stderr, "turner-server_e2e: %s\n", e.what());
		return EXIT_FAILURE;
	}
}
