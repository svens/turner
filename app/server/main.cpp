#include <app/server/host.hpp>
#include <app/server/startup_config.hpp>
#include <app/server/static_config.hpp>
#include <app/common/command_line.hpp>
#include <app/common/process.hpp>
#include <pal/version.hpp>
#include <atomic>
#include <csignal>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <format>
#include <memory>
#include <print>
#include <span>
#include <stdexcept>
#include <string_view>
#include <thread>

#if __pal_os_windows
	#include <io.h>
#else
	#include <unistd.h>
#endif

namespace
{

using namespace turner::app_common;
using turner::app_server::host;
using turner::app_server::startup_config;
using turner::app_server::static_config;

std::atomic<bool> stopped = false;
static_assert(std::atomic<bool>::is_always_lock_free);

void on_signal (int)
{
	stopped = true;
}

constexpr std::string_view usage =
	"usage: turner-server --listen=<ip>... [options]\n"
	"\n"
	"  --listen=<ip>          address to serve on, repeatable\n"
	"  --udp-port=<port>      UDP port of every address (default: 3478, 0: any free)\n"
	"  --tcp-port=<port>      TCP port of every address (default: 3478, 0: any free)\n"
	"  --stop-on-stdin-close  stop when standard input is closed\n"
	"  --help                 show this text\n"
	"\n"
	"Prints URI of each bound endpoint when ready.\n"
;

struct options
{
	startup_config config{};
	bool stop_on_stdin_close = false;
	bool help = false;

	static options parse (std::span<const char *const> args);
};

options options::parse (std::span<const char *const> args)
{
	options result;
	parse_command_line(args, [&](std::string_view name, std::string_view value)
	{
		if (result.config.set_option(name, value))
		{
			return;
		}
		if (name == "--stop-on-stdin-close")
		{
			result.stop_on_stdin_close = true;
		}
		else if (name == "--help")
		{
			result.help = true;
		}
		else
		{
			throw std::runtime_error(std::format("unknown argument '{}'", name.empty() ? value : name));
		}
	});
	if (result.config.addresses.empty() && !result.help)
	{
		throw std::runtime_error("--listen is required");
	}
	return result;
}

// For an external process that manages the server as its child: closing the pipe to the server's standard input stops
// it, and so does the end of that process, however it ends
void stop_on_stdin_close ()
{
	std::thread{[]
	{
		char byte = 0;
		#if __pal_os_windows
		{
			while (::_read(0, &byte, 1) > 0)
			{
			}
		}
		#else
		{
			while (::read(STDIN_FILENO, &byte, 1) > 0)
			{
			}
		}
		#endif
		stopped = true;
	}}.detach();
}

void configure (const options &options)
{
	this_process::raise_descriptor_limit(host::max_connections + static_config::spare_descriptors);

	std::signal(SIGINT, on_signal);
	std::signal(SIGTERM, on_signal);

	if (options.stop_on_stdin_close)
	{
		stop_on_stdin_close();
	}
}

void run (const options &options)
{
	const auto host = std::make_unique<::host>(options.config);

	for (const auto &endpoint: host->endpoints())
	{
		std::println("{}", to_uri(endpoint));
	}
	std::fflush(stdout);

	host->run(stopped);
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
		configure(options);
		run(options);
		return EXIT_SUCCESS;
	}
	catch (const std::exception &e)
	{
		std::fprintf(stderr, "turner-server: %s\n", e.what());
		return EXIT_FAILURE;
	}
}
