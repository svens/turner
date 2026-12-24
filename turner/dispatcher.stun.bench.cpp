// Benchmark results
//
// benchmark                                         Linux/GCC   macOS/clang   Windows/MSVC
// binding/switch                                       2.3 ns        2.9 ns         1.9 ns
// binding/dispatch                                     2.3 ns        2.6 ns         2.4 ns
// binding_indication/switch                            1.2 ns        2.6 ns         2.0 ns
// binding_indication/dispatch                          2.8 ns        2.4 ns         2.5 ns
// unregistered_request/switch                          6.2 ns        4.5 ns         5.2 ns
// unregistered_request/dispatch                        5.7 ns        4.5 ns         6.7 ns
// unregistered_other/switch                            5.2 ns        5.1 ns         5.0 ns
// unregistered_other/dispatch                          5.9 ns        4.8 ns         6.3 ns
// read_failure/switch                                  9.5 ns       12.8 ns        15.9 ns
// read_failure/dispatch                                6.5 ns        7.9 ns         6.4 ns

#include <turner/bench.hpp>
#include <turner/dispatcher.bench.hpp>
#include <turner/dispatcher.hpp>
#include <turner/stun.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{

using turner::stun;
using turner_bench::handler;
using turner_bench::tag;
using turner_bench::unhandled_other_handler;
using turner_bench::unhandled_request_handler;
using turner_bench::dispatcher_stun::binding;
using turner_bench::dispatcher_stun::binding_indication;
using turner_bench::dispatcher_stun::read_failure;
using turner_bench::dispatcher_stun::unregistered_other;
using turner_bench::dispatcher_stun::unregistered_request;

auto make_dispatcher () noexcept
{
	return turner::message_dispatcher<stun>{}
		.on<stun::binding::request>(handler<tag::binding>)
		.on<stun::binding::indication>(handler<tag::binding_indication>)
		.on<stun::binding::success>(handler<tag::binding_success>)
		.on_unhandled_request(unhandled_request_handler)
		.on_unhandled_other(unhandled_other_handler)
	;
}

TEMPLATE_TEST_CASE("dispatcher/stun/dispatch", "[!benchmark]",
	binding,
	binding_indication,
	unregistered_request,
	unregistered_other,
	read_failure)
{
	const auto dispatcher = make_dispatcher();
	auto message = TestType::make();
	const auto parsed = turner_bench::parse<stun>(message);
	REQUIRE(dispatcher.dispatch(parsed) == TestType::expected);

	BENCHMARK("dispatch")
	{
		return dispatcher.dispatch(parsed);
	};
}

} // namespace
