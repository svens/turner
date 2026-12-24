// Benchmark results
//
// benchmark                                         Linux/GCC   macOS/clang   Windows/MSVC
// allocate/switch                                     10.1 ns       10.7 ns        14.0 ns
// allocate/dispatch                                    8.9 ns       11.9 ns        11.8 ns
// send_request/switch                                 24.2 ns       16.3 ns        31.3 ns
// send_request/dispatch                               23.1 ns       16.3 ns        31.4 ns
// data_indication/switch                              16.2 ns       10.9 ns        28.0 ns
// data_indication/dispatch                            15.9 ns       11.4 ns        26.0 ns
// unregistered_request/switch                          5.8 ns        4.3 ns         5.5 ns
// unregistered_request/dispatch                        4.4 ns        4.2 ns         5.7 ns
// unregistered_other/switch                            6.1 ns        4.0 ns         5.0 ns
// unregistered_other/dispatch                          3.7 ns        4.9 ns         5.0 ns
// read_failure/switch                                 14.9 ns       14.8 ns        16.2 ns
// read_failure/dispatch                                8.8 ns       10.0 ns        12.1 ns

#include <turner/bench.hpp>
#include <turner/dispatcher.bench.hpp>
#include <turner/dispatcher.hpp>
#include <turner/msturn.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{

using turner::msturn;
using turner_bench::handler;
using turner_bench::tag;
using turner_bench::unhandled_other_handler;
using turner_bench::unhandled_request_handler;
using turner_bench::dispatcher_msturn::allocate;
using turner_bench::dispatcher_msturn::data_indication;
using turner_bench::dispatcher_msturn::read_failure;
using turner_bench::dispatcher_msturn::send_request;
using turner_bench::dispatcher_msturn::unregistered_other;
using turner_bench::dispatcher_msturn::unregistered_request;

auto make_dispatcher () noexcept
{
	return turner::message_dispatcher<msturn>{}
		.on<msturn::allocate::request>(handler<tag::allocate>)
		.on<msturn::send_request::request>(handler<tag::send_request>)
		.on<msturn::set_active_destination::request>(handler<tag::set_active_destination>)
		.on<msturn::data_indication::indication>(handler<tag::data_indication>)
		.on_unhandled_request(unhandled_request_handler)
		.on_unhandled_other(unhandled_other_handler)
	;
}

TEMPLATE_TEST_CASE("dispatcher/msturn/dispatch", "[!benchmark]",
	allocate,
	send_request,
	data_indication,
	unregistered_request,
	unregistered_other,
	read_failure)
{
	const auto dispatcher = make_dispatcher();
	auto message = TestType::make();
	const auto parsed = turner_bench::parse<msturn>(message);
	REQUIRE(dispatcher.dispatch(parsed) == TestType::expected);

	BENCHMARK("dispatch")
	{
		return dispatcher.dispatch(parsed);
	};
}

} // namespace
