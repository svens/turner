// Benchmark results
//
// benchmark                                         Linux/GCC   macOS/clang   Windows/MSVC
// binding/switch                                       2.5 ns        3.0 ns         3.0 ns
// binding/dispatch                                     2.3 ns        2.8 ns         2.3 ns
// refresh/switch                                      11.4 ns       10.0 ns        14.0 ns
// refresh/dispatch                                    10.3 ns        9.0 ns        13.5 ns
// send_indication/switch                              22.4 ns       18.7 ns        25.8 ns
// send_indication/dispatch                            21.0 ns       21.7 ns        26.5 ns
// unregistered_request/switch                          7.0 ns        4.6 ns         5.9 ns
// unregistered_request/dispatch                        6.5 ns        5.4 ns         6.6 ns
// unregistered_other/switch                            5.3 ns        4.7 ns         5.4 ns
// unregistered_other/dispatch                          6.5 ns        4.3 ns         6.5 ns
// read_failure/switch                                 13.3 ns       14.5 ns        16.7 ns
// read_failure/dispatch                                7.8 ns        9.9 ns        12.1 ns

#include <turner/bench.hpp>
#include <turner/dispatcher.bench.hpp>
#include <turner/dispatcher.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{

using turner::stun;
using turner::turn;
using turner_bench::handler;
using turner_bench::tag;
using turner_bench::unhandled_other_handler;
using turner_bench::unhandled_request_handler;
using turner_bench::dispatcher_turn::binding;
using turner_bench::dispatcher_turn::read_failure;
using turner_bench::dispatcher_turn::refresh;
using turner_bench::dispatcher_turn::send_indication;
using turner_bench::dispatcher_turn::unregistered_other;
using turner_bench::dispatcher_turn::unregistered_request;

auto make_dispatcher () noexcept
{
	return turner::message_dispatcher<turn>{}
		.on<stun::binding::request>(handler<tag::binding>)
		.on<turn::allocate::request>(handler<tag::allocate>)
		.on<turn::refresh::request>(handler<tag::refresh>)
		.on<turn::create_permission::request>(handler<tag::create_permission>)
		.on<turn::channel_bind::request>(handler<tag::channel_bind>)
		.on<turn::send_indication::indication>(handler<tag::send_indication>)
		.on_unhandled_request(unhandled_request_handler)
		.on_unhandled_other(unhandled_other_handler)
	;
}

TEMPLATE_TEST_CASE("dispatcher/turn/dispatch", "[!benchmark]",
	binding,
	refresh,
	send_indication,
	unregistered_request,
	unregistered_other,
	read_failure)
{
	const auto dispatcher = make_dispatcher();
	auto message = TestType::make();
	const auto parsed = turner_bench::parse<turn>(message);
	REQUIRE(dispatcher.dispatch(parsed) == TestType::expected);

	BENCHMARK("dispatch")
	{
		return dispatcher.dispatch(parsed);
	};
}

} // namespace
