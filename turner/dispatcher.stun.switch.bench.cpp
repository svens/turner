#include <turner/bench.hpp>
#include <turner/dispatcher.bench.hpp>
#include <turner/reader.hpp>
#include <turner/stun.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{

using turner::stun;
using turner_bench::read_and_call;
using turner_bench::tag;
using turner_bench::unregistered;
using turner_bench::dispatcher_stun::binding;
using turner_bench::dispatcher_stun::binding_indication;
using turner_bench::dispatcher_stun::read_failure;
using turner_bench::dispatcher_stun::server;
using turner_bench::dispatcher_stun::unregistered_other;
using turner_bench::dispatcher_stun::unregistered_request;

tag handle (const turner::message_reader<stun> &message) noexcept
{
	switch (message.type())
	{
		case stun::binding::request::type:
			return read_and_call<stun::binding::request, server>(message, server::handle_binding());
		case stun::binding::indication::type:
			return read_and_call<stun::binding::indication, server>(
				message,
				server::handle_binding_indication()
			);
		case stun::binding::success::type:
			return read_and_call<stun::binding::success, server>(message, server::handle_binding_success());
		default:
			return unregistered<server>(message);
	}
}

TEMPLATE_TEST_CASE("dispatcher/stun/switch", "[!benchmark]",
	binding,
	binding_indication,
	unregistered_request,
	unregistered_other,
	read_failure)
{
	auto message = TestType::make();
	const auto parsed = turner_bench::parse<stun>(message);
	REQUIRE(handle(parsed) == TestType::expected);

	BENCHMARK("switch")
	{
		return handle(parsed);
	};
}

} // namespace
