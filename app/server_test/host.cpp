#include <app/server_test/host.hpp>

namespace turner::server_test
{

const server::service_datagram::action &host::deliver (const server::service_datagram &input)
{
	return service_datagram_actions.emplace_back(server_.on_service_datagram(now_, input));
}

} // namespace turner::server_test
