#include <app/server_e2e/case.hpp>
#include <app/server_e2e/check.hpp>
#include <app/server_e2e/client.hpp>
#include <app/server_e2e/message.hpp>
#include <turner/attribute.hpp>
#include <turner/stun.hpp>
#include <turner/value.hpp>
#include <pal/net/ip/tcp.hpp>
#include <cstddef>
#include <span>
#include <system_error>
#include <vector>

namespace turner::app_server_e2e
{

namespace
{

using pal::net::ip::tcp;
using binding = stun::binding;

void check_new_connection (const context &context)
{
	value_of(client<stun, tcp>{context}.request<binding::request>());
}

void wait_until_read (const context &context)
{
	check_new_connection(context);
}

} // namespace

static test_case split_request ()
{
	constexpr auto run = [](const context &context, tcp)
	{
		client<stun, tcp> client{context};
		const auto first = make_message<stun>(binding::request{});
		const auto second = make_message<stun>(binding::request{});
		const auto half = second.bytes.size() / 2;
		const auto head = std::span{second.bytes}.first(half);
		const auto tail = std::span{second.bytes}.subspan(half);

		auto bytes = first.bytes;
		bytes.append_range(head);
		client.send(bytes);
		value_of(client.receive_response(first));

		client.send(tail);
		value_of(client.receive_response(second));
	};
	return
	{
		.name = __func__,
		.tcp = run,
	};
}
template struct add_case<split_request>;

static test_case split_first_bytes ()
{
	constexpr auto run = [](const context &context, tcp)
	{
		client<stun, tcp> client{context};
		const auto request = make_message<stun>(binding::request{});
		const std::span bytes{request.bytes};
		client.send(bytes.first(1));
		wait_until_read(context);
		client.send(bytes.subspan(1));
		value_of(client.receive_response(request));
	};
	return
	{
		.name = __func__,
		.tcp = run,
	};
}
template struct add_case<split_first_bytes>;

static test_case combined_requests ()
{
	constexpr auto run = [](const context &context, tcp)
	{
		client<stun, tcp> client{context};
		const auto first = make_message<stun>(binding::request{});
		const auto second = make_message<stun>(binding::request{});
		auto bytes = first.bytes;
		bytes.append_range(second.bytes);
		client.send(bytes);
		value_of(client.receive_response(first));
		value_of(client.receive_response(second));
	};
	return
	{
		.name = __func__,
		.tcp = run,
	};
}
template struct add_case<combined_requests>;

static test_case pipelined_requests ()
{
	constexpr auto run = [](const context &context, tcp)
	{
		constexpr auto count = 10;
		constexpr auto unknown_optional = attribute<stun, bytes_value<600>, 0xffff>;

		client<stun, tcp> client{context};
		std::vector<message<stun>> requests;
		requests.reserve(count);
		std::vector<std::byte> bytes;
		for (auto i = 0; i < count; ++i)
		{
			const auto &request = requests.emplace_back(
				make_message<stun>(binding::request{}, unknown_optional)
			);
			bytes.append_range(request.bytes);
		}

		client.send(bytes);
		for (const auto &request: requests)
		{
			value_of(client.receive_response(request));
		}
	};
	return
	{
		.name = __func__,
		.tcp = run,
	};
}
template struct add_case<pipelined_requests>;

static test_case reconnect ()
{
	constexpr auto run = [](const context &context, tcp)
	{
		for (auto i = 0; i < 3; ++i)
		{
			check_new_connection(context);
		}
	};
	return
	{
		.name = __func__,
		.tcp = run,
	};
}
template struct add_case<reconnect>;

static test_case connect_only ()
{
	constexpr auto run = [](const context &context, tcp)
	{
		client<stun, tcp>{context}.close();
		check_new_connection(context);
	};
	return
	{
		.name = __func__,
		.tcp = run,
	};
}
template struct add_case<connect_only>;

static test_case client_reset ()
{
	constexpr auto run = [](const context &context, tcp)
	{
		client<stun, tcp> client{context};
		value_of(client.request<binding::request>());
		client.reset();
		check_new_connection(context);
	};
	return
	{
		.name = __func__,
		.tcp = run,
	};
}
template struct add_case<client_reset>;

static test_case reset_during_responses ()
{
	constexpr auto run = [](const context &context, tcp)
	{
		constexpr auto count = 3000;
		const auto request = make_message<stun>(binding::request{});
		std::vector<std::byte> bytes;
		bytes.reserve(count * request.bytes.size());
		for (auto i = 0; i < count; ++i)
		{
			bytes.append_range(request.bytes);
		}

		// Under load the server may finish all responses before the reset arrives,
		// and then its send never fails: repeat to make that unlikely for the whole case
		for (auto i = 0; i < 5; ++i)
		{
			client<stun, tcp> client{context};
			client.send(bytes);
			client.reset();
		}
		check_new_connection(context);
	};
	return
	{
		.name = __func__,
		.tcp = run,
	};
}
template struct add_case<reset_during_responses>;

static test_case malformed ()
{
	constexpr auto run = [](const context &context, tcp)
	{
		client<stun, tcp> client{context};
		auto request = make_message<stun>(binding::request{});
		request.bytes[stun::cookie_offset] = std::byte{0xff};
		client.send(request.bytes);
		check_error(client.receive(context.deadline), std::errc::connection_reset);
	};
	return
	{
		.name = __func__,
		.tcp = run,
		.child_only = true,
	};
}
template struct add_case<malformed>;

static test_case oversized ()
{
	constexpr auto run = [](const context &context, tcp)
	{
		client<stun, tcp> client{context};
		client.send(make_oversized_request().bytes);
		check_error(client.receive(context.deadline), std::errc::connection_reset);
	};
	return
	{
		.name = __func__,
		.tcp = run,
		.child_only = true,
	};
}
template struct add_case<oversized>;

} // namespace turner::app_server_e2e
