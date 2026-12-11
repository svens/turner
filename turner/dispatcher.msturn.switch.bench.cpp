#include <turner/bench.hpp>
#include <turner/dispatcher.bench.hpp>
#include <turner/msturn.hpp>
#include <turner/reader.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{

using turner::msturn;
using turner_bench::read_and_call;
using turner_bench::tag;
using turner_bench::unregistered;
using turner_bench::dispatcher_msturn::allocate;
using turner_bench::dispatcher_msturn::data_indication;
using turner_bench::dispatcher_msturn::read_failure;
using turner_bench::dispatcher_msturn::send_request;
using turner_bench::dispatcher_msturn::server;
using turner_bench::dispatcher_msturn::unregistered_other;
using turner_bench::dispatcher_msturn::unregistered_request;

tag handle (const turner::message_reader<msturn> &message) noexcept
{
	switch (message.type())
	{
		case msturn::allocate::request::type:
			return read_and_call<msturn::allocate::request, server>(message, server::handle_allocate());
		case msturn::send_request::request::type:
			return read_and_call<msturn::send_request::request, server>(
				message,
				server::handle_send_request()
			);
		case msturn::set_active_destination::request::type:
			return read_and_call<msturn::set_active_destination::request, server>(
				message,
				server::handle_set_active_destination()
			);
		case msturn::data_indication::indication::type:
			return read_and_call<msturn::data_indication::indication, server>(
				message,
				server::handle_data_indication()
			);
		default:
			return unregistered<server>(message);
	}
}

TEMPLATE_TEST_CASE("dispatcher/msturn/switch", "[!benchmark]",
	allocate,
	send_request,
	data_indication,
	unregistered_request,
	unregistered_other,
	read_failure)
{
	auto message = TestType::make();
	const auto parsed = turner_bench::parse<msturn>(message);
	REQUIRE(handle(parsed) == TestType::expected);

	BENCHMARK("switch")
	{
		return handle(parsed);
	};
}

} // namespace
