#include <app/server_e2e/case.hpp>
#include <app/server_e2e/check.hpp>
#include <app/server_e2e/client.hpp>
#include <app/server_e2e/message.hpp>
#include <turner/stun.hpp>
#include <pal/net/ip/udp.hpp>
#include <cstddef>

namespace turner::app_server_e2e
{

namespace
{

using pal::net::ip::udp;
using binding = stun::binding;

} // namespace

static test_case malformed ()
{
	constexpr auto run = [](const context &context, udp)
	{
		client<stun, udp> client{context};
		auto request = make_message<stun>(binding::request{});
		request.bytes[stun::cookie_offset] = std::byte{0xff};
		client.send(request.bytes);
		value_of(client.request<binding::request>());
	};
	return
	{
		.name = __func__,
		.udp = run,
	};
}
template struct add_case<malformed>;

static test_case oversized ()
{
	constexpr auto run = [](const context &context, udp)
	{
		client<stun, udp> client{context};
		client.send(make_oversized_request().bytes);
		value_of(client.request<binding::request>());
	};
	return
	{
		.name = __func__,
		.udp = run,
		.child_only = true,
	};
}
template struct add_case<oversized>;

} // namespace turner::app_server_e2e
