#include <app/server_e2e/case.hpp>
#include <app/server_e2e/check.hpp>
#include <app/server_e2e/client.hpp>
#include <app/server_e2e/message.hpp>
#include <turner/attribute.hpp>
#include <turner/protocol_error.hpp>
#include <turner/stun.hpp>
#include <turner/value.hpp>
#include <pal/net/ip/tcp.hpp>
#include <pal/net/ip/udp.hpp>
#include <cstdint>

namespace turner::app_server_e2e
{

namespace
{

using pal::net::ip::tcp;
using pal::net::ip::udp;
using binding = stun::binding;

} // namespace

static test_case request ()
{
	constexpr auto run = [](const context &context, auto transport)
	{
		client<stun, decltype(transport)> client{context};
		const auto first = value_of(client.template request<binding::request>());
		const auto second = value_of(client.template request<binding::request>());
		check_equal(*second.xor_mapped_address, *first.xor_mapped_address);
		if (context.child_mode)
		{
			check_equal(*first.xor_mapped_address, client.local_address());
		}
	};
	return
	{
		.name = __func__,
		.udp = run,
		.tcp = run,
	};
}
template struct add_case<request>;

static test_case indication ()
{
	constexpr auto run = [](const context &context, auto transport)
	{
		client<stun, decltype(transport)> client{context};
		client.send(make_message<stun>(binding::indication{}).bytes);
		value_of(client.template request<binding::request>());
	};
	return
	{
		.name = __func__,
		.udp = run,
		.tcp = run,
	};
}
template struct add_case<indication>;

static test_case unknown_attribute ()
{
	constexpr auto run = [](const context &context, auto transport)
	{
		constexpr std::uint16_t type = 0x0024;
		constexpr auto unknown = attribute<stun, bytes_value<4>, type>;

		client<stun, decltype(transport)> client{context};
		const auto request = make_message<stun>(binding::request{}, unknown);
		const auto response = value_of(client.exchange(request));
		const auto message = value_of(stun::parse(response, response.size()));
		check(message.type() == binding::failure_type::type, "not an error response");
		const auto error = value_of(message.read(stun::error_code));
		check(error.code == protocol_errc::unknown_attribute, "error code is not 420");
		const auto types = value_of(message.read(stun::unknown_attributes));
		check(types == attribute_type_list{{type}}, "unexpected UNKNOWN-ATTRIBUTES");
	};
	return
	{
		.name = __func__,
		.udp = run,
		.tcp = run,
	};
}
template struct add_case<unknown_attribute>;

} // namespace turner::app_server_e2e
