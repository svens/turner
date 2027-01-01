#pragma once

/**
 * \file app/server_e2e/driver.hpp
 * Selects and runs cases
 */

#include <app/common/command_line.hpp>
#include <app/server_e2e/case.hpp>
#include <app/server_e2e/watchdog.hpp>
#include <turner/session.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <regex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace turner::app_server_e2e
{

/// Case on one transport and address family, or one that starts its own servers
struct selected_case
{
	/// Name: case, and transport and address family if it has them
	std::string name;

	/// Function of the case
	std::function<void(const context &)> run;

	/// Transport and address family of a server
	struct server_kind
	{
		turner::transport transport;
		bool is_v4;
	};

	/// Server it needs, or nothing if it starts its own servers
	std::optional<server_kind> server{};

	/// \see test_case::is_long
	bool is_long = false;
};

/// Return registered cases on all transports and address families that match every one of \a filters, each anywhere in
/// the name, sorted by name. Cases for child mode only are left out unless \a child_mode.
[[nodiscard]] std::vector<selected_case> select_cases (
	std::span<const std::regex> filters,
	bool child_mode
);

/// How cases are run
struct run_options
{
	/// Most cases run at once
	std::size_t jobs;

	/// Seed of the order
	std::uint32_t seed;

	/// True if the server is a child process of this one
	bool child_mode;

	/// Report passed cases too
	bool verbose;

	/// Report events and messages of every reported case
	bool trace;
};

/// Run \a cases in random order and return names of failed ones. A case that needs a server is reported as skipped if
/// \a servers has none for it.
[[nodiscard]] std::vector<std::string> run_cases (
	std::vector<selected_case> cases,
	std::span<const app_common::service_endpoint> servers,
	const run_options &options,
	watchdog &watchdog
);

/// Report activity \a name that took longer than \a timeout, followed by \a text
void print_stuck (std::string_view name, std::chrono::seconds timeout, std::string_view text = {});

} // namespace turner::app_server_e2e
