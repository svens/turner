#pragma once

/**
 * \file app/server_e2e/server.hpp
 * Starting and stopping turner-server, and its endpoints
 */

#include <app/common/command_line.hpp>
#include <app/server_e2e/process.hpp>
#include <turner/session.hpp>
#include <cstddef>
#include <cstdlib>
#include <span>
#include <string>
#include <vector>

namespace turner::app_server_e2e
{

/// Return command that starts turner-server with \a args
[[nodiscard]] std::vector<std::string> make_command (std::vector<std::string> args);

/// Return \a count endpoints printed by starting \a server
[[nodiscard]] std::vector<app_common::service_endpoint> read_endpoints (const process &server, std::size_t count);

/// Return endpoint of \a servers for \a transport and address family, or nullptr if there is none
[[nodiscard]] const app_common::service_endpoint *find_server (
	std::span<const app_common::service_endpoint> servers,
	transport transport,
	bool is_v4
);

/// Wait until \a server exits and fail unless its exit code is \a expected_code
void check_exit (const process &server, int expected_code = EXIT_SUCCESS);

} // namespace turner::app_server_e2e
