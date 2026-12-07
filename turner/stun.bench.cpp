// Benchmark results
//
// benchmark                                                   Linux/GCC   macOS/clang   Windows/MSVC
// binding_request/parse                                          4.8 ns        5.7 ns         9.6 ns
// binding_request/write                                          2.6 ns        1.8 ns         6.7 ns
// binding_request/respond                                        9.0 ns       16.6 ns        35.1 ns
// binding_request_fingerprint/parse                             19.7 ns       16.8 ns        25.7 ns
// binding_request_fingerprint/write                             11.9 ns       12.6 ns        33.9 ns
// binding_request_fingerprint/respond                           36.7 ns       39.0 ns        75.7 ns
// authenticated_binding_request<sha1>/parse                     13.5 ns       10.9 ns        13.7 ns
// authenticated_binding_request<sha1>/read                      17.3 ns       14.7 ns        26.8 ns
// authenticated_binding_request<sha1>/read content              17.6 ns       19.3 ns        29.3 ns
// authenticated_binding_request<sha1>/verify                   262.4 ns      261.6 ns       305.2 ns
// authenticated_binding_request<sha1>/write                    220.5 ns      243.0 ns       282.4 ns
// authenticated_binding_request<sha1>/respond                  249.2 ns      247.9 ns       313.1 ns
// authenticated_binding_request<sha256>/parse                   13.3 ns       12.6 ns        13.5 ns
// authenticated_binding_request<sha256>/read                    17.4 ns       15.2 ns        26.7 ns
// authenticated_binding_request<sha256>/read content            18.1 ns       20.1 ns        27.9 ns
// authenticated_binding_request<sha256>/verify                 443.5 ns      438.8 ns       423.5 ns
// authenticated_binding_request<sha256>/write                  403.0 ns      392.6 ns       387.8 ns
// authenticated_binding_request<sha256>/respond                423.9 ns      402.1 ns       413.8 ns
// binding_success<peer_address>/parse                           42.3 ns       40.6 ns        47.0 ns
// binding_success<peer_address>/read                            62.1 ns       62.7 ns        70.2 ns
// binding_success<peer_address>/read content                    49.1 ns       53.8 ns        70.5 ns
// binding_success<peer_address>/verify                         261.5 ns      260.5 ns       314.2 ns
// binding_success<peer_address>/write                          260.6 ns      260.7 ns       341.9 ns
// binding_success<rfc5769_ipv6_address>/parse                   46.6 ns       48.4 ns        59.2 ns
// binding_success<rfc5769_ipv6_address>/read                    59.8 ns       73.1 ns        85.1 ns
// binding_success<rfc5769_ipv6_address>/read content            50.3 ns       64.4 ns        85.5 ns
// binding_success<rfc5769_ipv6_address>/verify                 331.9 ns      339.1 ns       413.5 ns
// binding_success<rfc5769_ipv6_address>/write                  350.0 ns      344.4 ns       448.1 ns
// binding_failure/parse                                         13.6 ns       11.0 ns        13.5 ns
// binding_failure/read                                          29.4 ns       29.3 ns        37.9 ns
// binding_failure/read content                                  26.2 ns       23.4 ns        42.0 ns
// binding_failure/write                                         15.3 ns       18.3 ns        35.8 ns

#include <turner/bench.hpp>
#include <turner/attribute.hpp>
#include <turner/integrity.hpp>
#include <turner/stun.hpp>
#include <turner/test.hpp>
#include <turner/value.hpp>
#include <turner/writer.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace
{

using turner::stun;
using turner_bench::sha1;
using turner_bench::sha256;
using turner_test::peer_address;
using turner_test::rfc5769_ipv6_address;
using turner_test::stun_id;

using message_result = pal::result<std::span<const std::byte>>;

constexpr stun::binding::success success{.xor_mapped_address = peer_address};

struct binding_request
{
	[[nodiscard]] static message_result write (std::span<std::byte> buffer) noexcept
	{
		return turner::message_writer<stun>{buffer, stun_id, stun::binding::request{}}.finish();
	}

	[[nodiscard]] static message_result respond (turner::message_reader<stun> request) noexcept
	{
		return std::move(request).to_response(success).finish();
	}
};

struct binding_request_fingerprint
{
	[[nodiscard]] static message_result write (std::span<std::byte> buffer) noexcept
	{
		return turner::message_writer<stun>{buffer, stun_id, stun::binding::request{}}
			.finish(stun::fingerprint);
	}

	[[nodiscard]] static message_result respond (turner::message_reader<stun> request) noexcept
	{
		return std::move(request).to_response(success).finish(stun::fingerprint);
	}
};

template <turner::integrity_algorithm Algorithm>
struct authenticated_binding_request
{
	static constexpr auto attributes = turner::attributes<stun::username>;
	using content = stun::credentials;

	static stun::integrity_key &key ()
	{
		static auto integrity = turner_bench::key<stun, Algorithm>();
		return integrity;
	}

	[[nodiscard]] static message_result write (std::span<std::byte> buffer)
	{
		return turner::message_writer<stun>{buffer, stun_id, stun::binding::request{}}
			.write(stun::credentials{.username = "user"})
			.finish(key());
	}

	[[nodiscard]] static message_result respond (turner::message_reader<stun> request)
	{
		return std::move(request).to_response(success).finish(key());
	}
};

template <const turner::transport_address &Mapped>
struct binding_success
{
	static constexpr auto attributes = turner::attributes<stun::xor_mapped_address, stun::software>;
	using content = stun::binding::success;

	static stun::integrity_key &key ()
	{
		static auto integrity = turner_bench::key<stun, sha1>();
		return integrity;
	}

	[[nodiscard]] static message_result write (std::span<std::byte> buffer)
	{
		return turner::message_writer<stun>{
			buffer,
			stun_id,
			stun::binding::success{.xor_mapped_address = Mapped}
		}
			.write(stun::software, "test vector")
			.finish(key(), stun::fingerprint);
	}
};

struct binding_failure
{
	static constexpr auto attributes = turner::attributes<stun::error_code, stun::unknown_attributes>;
	using content = stun::binding::failure;

	[[nodiscard]] static message_result write (std::span<std::byte> buffer) noexcept
	{
		return turner::message_writer<stun>{
			buffer,
			stun_id,
			stun::binding::failure{
				.error_code = turner::protocol_errc::unknown_attribute,
				.unknown_attributes = turner::attribute_type_list{{0x0024, 0x0025}},
			}
		}.finish();
	}
};

TEMPLATE_TEST_CASE("stun", "[!benchmark]",
	binding_request,
	binding_request_fingerprint,
	authenticated_binding_request<sha1>,
	authenticated_binding_request<sha256>,
	binding_success<peer_address>,
	binding_success<rfc5769_ipv6_address>,
	binding_failure)
{
	std::vector<std::byte> buffer(256);
	auto message = turner_bench::written(TestType::write(buffer));

	BENCHMARK("parse")
	{
		return stun::parse(message, message.size());
	};

	if constexpr (requires { TestType::attributes; })
	{
		BENCHMARK("read")
		{
			return turner_bench::parse<stun>(message).read(TestType::attributes);
		};
	}

	if constexpr (requires { typename TestType::content; })
	{
		BENCHMARK("read content")
		{
			return turner_bench::parse<stun>(message).template read<typename TestType::content>();
		};
	}

	if constexpr (requires { TestType::key(); })
	{
		auto &key = TestType::key();
		const auto parsed = turner_bench::parse<stun>(message);
		REQUIRE(parsed.verify(key));

		BENCHMARK("verify")
		{
			return parsed.verify(key);
		};
	}

	BENCHMARK("write")
	{
		return TestType::write(buffer);
	};

	if constexpr (requires { &TestType::respond; })
	{
		std::vector<std::byte> working(256);
		const auto respond = [&]
		{
			std::ranges::copy(message, working.begin());
			return TestType::respond(stun::parse(working, message.size()).value());
		};
		REQUIRE(respond());

		BENCHMARK("respond")
		{
			return respond();
		};
	}
}

} // namespace
