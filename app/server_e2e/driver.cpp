#include <app/server_e2e/driver.hpp>
#include <app/server_e2e/check.hpp>
#include <app/server_e2e/server.hpp>
#include <app/server_e2e/static_config.hpp>
#include <app/server_e2e/trace.hpp>
#include <pal/async/event_loop.hpp>
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <exception>
#include <format>
#include <functional>
#include <mutex>
#include <print>
#include <random>
#include <regex>
#include <string_view>
#include <thread>
#include <utility>

namespace turner::app_server_e2e
{

namespace
{

using seconds = std::chrono::duration<double>;

bool matches (std::string_view name, std::span<const std::regex> filters)
{
	return std::ranges::all_of(filters, [&](const auto &filter)
	{
		return std::regex_search(name.begin(), name.end(), filter);
	});
}

std::string full_name (const test_case &test_case)
{
	constexpr std::string_view root = "scenario/";
	constexpr std::string_view extension = ".cpp";

	std::string file{test_case.where.file_name()};
	std::ranges::replace(file, '\\', '/');
	file.erase(0, file.rfind(root) + root.size());
	file.erase(file.size() - extension.size());
	return std::format("{}/{}", file, test_case.name);
}

template <typename Transport>
std::function<void(const context &)> with_transport (void (*run) (const context &, Transport))
{
	if (run == nullptr)
	{
		return {};
	}
	return [run](const context &context)
	{
		run(context, typename Transport::endpoint{context.server->address, context.server->port}.protocol());
	};
}

} // namespace

constinit const registered_case *registered_case::first = nullptr;

std::vector<selected_case> select_cases (
	std::span<const std::regex> filters,
	bool child_mode)
{
	std::vector<selected_case> result;
	const auto add = [&](const test_case &test_case, transport transport, bool is_v4)
	{
		const auto is_udp = transport == transport::datagram;
		auto run = is_udp ? with_transport(test_case.udp) : with_transport(test_case.tcp);
		if (!run)
		{
			return;
		}
		auto name = std::format(
			"{}/{}/{}",
			full_name(test_case),
			is_udp ? "udp" : "tcp",
			is_v4 ? "ipv4" : "ipv6"
		);
		if (matches(name, filters))
		{
			result.push_back(
			{
				.name = std::move(name),
				.run = std::move(run),
				.server = selected_case::server_kind{.transport = transport, .is_v4 = is_v4},
				.is_long = test_case.is_long,
			});
		}
	};
	for (const auto *entry = registered_case::first; entry != nullptr; entry = entry->next)
	{
		const auto test_case = entry->make();
		if ((test_case.child_only || test_case.process != nullptr) && !child_mode)
		{
			continue;
		}
		if (test_case.process != nullptr)
		{
			if (auto name = full_name(test_case); matches(name, filters))
			{
				result.push_back(
				{
					.name = std::move(name),
					.run = test_case.process,
					.is_long = test_case.is_long,
				});
			}
		}
		for (const auto transport: {transport::datagram, transport::stream})
		{
			add(test_case, transport, true);
			add(test_case, transport, false);
		}
	}
	std::ranges::sort(result, {}, &selected_case::name);
	return result;
}

std::vector<std::string> run_cases (
	std::vector<selected_case> cases,
	std::span<const app_common::service_endpoint> servers,
	const run_options &options,
	watchdog &watchdog)
{
	std::ranges::shuffle(cases, std::mt19937{options.seed});

	using clock = std::chrono::steady_clock;
	const auto start = clock::now();

	std::mutex mutex;
	std::size_t next = 0;
	std::size_t passed = 0;
	std::size_t skipped = 0;
	std::vector<std::string> failed;

	const auto take = [&]() -> const selected_case *
	{
		const std::lock_guard lock{mutex};
		return next == cases.size() ? nullptr : &cases[next++];
	};

	const auto run = [&](const selected_case &selected, pal::async::event_loop &loop)
	{
		const auto *server = selected.server
			? find_server(servers, selected.server->transport, selected.server->is_v4)
			: nullptr
		;
		if (selected.server && server == nullptr)
		{
			const std::lock_guard lock{mutex};
			std::println("skipped  {}: no server", selected.name);
			++skipped;
			return;
		}
		const auto timeout = selected.is_long
			? static_config::long_case_timeout
			: static_config::case_timeout
		;
		const auto watchdog_timeout = timeout + static_config::watchdog_margin;
		trace trace{options.trace};
		const auto case_start = clock::now();
		try
		{
			watchdog.guard(watchdog_timeout, [&]
			{
				selected.run(
				{
					.server = server,
					.child_mode = options.child_mode,
					.trace = trace,
					.loop = loop,
					.deadline = pal::async::event_loop::clock::now() + timeout,
				});
			}, [&] { print_stuck(selected.name, watchdog_timeout, trace.text()); });
			const std::lock_guard lock{mutex};
			if (options.verbose)
			{
				const auto text = trace.text();
				std::println("passed   {}{}{}", selected.name, text, text.empty() ? "" : "\n");
			}
			++passed;
		}
		catch (const std::exception &e)
		{
			const std::lock_guard lock{mutex};
			std::println(
				"failed   {} ({:.1f} s)\n  {}{}\n",
				selected.name,
				seconds{clock::now() - case_start}.count(),
				e.what(),
				trace.text()
			);
			failed.push_back(selected.name);
		}
	};

	const auto work = [&]
	{
		try
		{
			auto loop = value_of(pal::async::make_loop());
			while (const auto *selected = take())
			{
				run(*selected, loop);
			}
		}
		catch (const std::exception &e)
		{
			const std::lock_guard lock{mutex};
			std::println("failed   worker\n  {}\n", e.what());
			failed.emplace_back("worker");
		}
	};

	{
		std::vector<std::jthread> workers;
		workers.reserve(options.jobs);
		for (std::size_t i = 0; i < options.jobs; ++i)
		{
			workers.emplace_back(work);
		}
	}

	std::println(
		"{} passed, {} failed, {} skipped in {:.1f} s",
		passed,
		failed.size(),
		skipped,
		seconds{clock::now() - start}.count()
	);
	return failed;
}

void print_stuck (std::string_view name, std::chrono::seconds timeout, std::string_view text)
{
	std::println("stuck    {} ({:.1f} s){}", name, seconds{timeout}.count(), text);
}

} // namespace turner::app_server_e2e
