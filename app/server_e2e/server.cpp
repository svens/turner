#include <app/server_e2e/server.hpp>
#include <app/server_e2e/check.hpp>
#include <algorithm>
#include <format>

namespace turner::app_server_e2e
{

std::vector<std::string> make_command (std::vector<std::string> args)
{
	args.insert(args.begin(), __turner_server_path);
	return args;
}

std::vector<app_common::service_endpoint> read_endpoints (const process &server, std::size_t count)
{
	std::vector<app_common::service_endpoint> result;
	while (result.size() < count)
	{
		result.push_back(app_common::to_service_endpoint("turner-server", server.read_line()));
	}
	return result;
}

const app_common::service_endpoint *find_server (
	std::span<const app_common::service_endpoint> servers,
	transport transport,
	bool is_v4)
{
	const auto it = std::ranges::find_if(servers, [&](const auto &server)
	{
		return server.transport == transport && server.address.is_v4() == is_v4;
	});
	return it == servers.end() ? nullptr : &*it;
}

void check_exit (const process &server, int expected_code)
{
	const auto code = server.wait();
	check(code == expected_code, std::format("turner-server exited with {}, expected {}", code, expected_code));
}

} // namespace turner::app_server_e2e
