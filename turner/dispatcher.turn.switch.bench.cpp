#include <turner/bench.hpp>
#include <turner/dispatcher.bench.hpp>
#include <turner/reader.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{

using turner::stun;
using turner::turn;
using turner_bench::read_and_call;
using turner_bench::tag;
using turner_bench::unregistered;
using turner_bench::dispatcher_turn::binding;
using turner_bench::dispatcher_turn::read_failure;
using turner_bench::dispatcher_turn::refresh;
using turner_bench::dispatcher_turn::send_indication;
using turner_bench::dispatcher_turn::server;
using turner_bench::dispatcher_turn::unregistered_other;
using turner_bench::dispatcher_turn::unregistered_request;

tag handle (const turner::message_reader<turn> &message) noexcept
{
	switch (message.type())
	{
		case stun::binding::request::type:
			return read_and_call<stun::binding::request, server>(message, server::handle_binding());
		case turn::allocate::request::type:
			return read_and_call<turn::allocate::request, server>(message, server::handle_allocate());
		case turn::refresh::request::type:
			return read_and_call<turn::refresh::request, server>(message, server::handle_refresh());
		case turn::create_permission::request::type:
			return read_and_call<turn::create_permission::request, server>(
				message,
				server::handle_create_permission()
			);
		case turn::channel_bind::request::type:
			return read_and_call<turn::channel_bind::request, server>(
				message,
				server::handle_channel_bind()
			);
		case turn::send_indication::indication::type:
			return read_and_call<turn::send_indication::indication, server>(
				message,
				server::handle_send_indication()
			);
		default:
			return unregistered<server>(message);
	}
}

TEMPLATE_TEST_CASE("dispatcher/turn/switch", "[!benchmark]",
	binding,
	refresh,
	send_indication,
	unregistered_request,
	unregistered_other,
	read_failure)
{
	auto message = TestType::make();
	const auto parsed = turner_bench::parse<turn>(message);
	REQUIRE(handle(parsed) == TestType::expected);

	BENCHMARK("switch")
	{
		return handle(parsed);
	};
}

} // namespace
