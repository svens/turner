// Benchmark results
//
// benchmark                                                   Linux/GCC   macOS/clang   Windows/MSVC
// binding_request/parse                                          4.6 ns        5.8 ns         9.2 ns
// binding_request/write                                          2.5 ns        1.7 ns         6.3 ns
// binding_request/respond                                       10.7 ns       15.2 ns        33.7 ns
// binding_request_fingerprint/parse                             19.2 ns       16.0 ns        25.2 ns
// binding_request_fingerprint/write                             12.1 ns       12.8 ns        32.5 ns
// binding_request_fingerprint/respond                           35.4 ns       39.0 ns        75.8 ns
// authenticated_binding_request<sha1>/parse                     13.2 ns       12.5 ns        13.2 ns
// authenticated_binding_request<sha1>/read                      18.7 ns       14.4 ns        24.5 ns
// authenticated_binding_request<sha1>/read content              18.0 ns       18.9 ns        26.0 ns
// authenticated_binding_request<sha1>/verify                   274.7 ns      279.5 ns       314.2 ns
// authenticated_binding_request<sha1>/write                    232.0 ns      253.6 ns       276.4 ns
// authenticated_binding_request<sha1>/respond                  250.8 ns      275.4 ns       308.6 ns
// authenticated_binding_request<sha256>/parse                   13.7 ns       12.8 ns        14.4 ns
// authenticated_binding_request<sha256>/read                    17.9 ns       14.9 ns        25.6 ns
// authenticated_binding_request<sha256>/read content            16.5 ns       18.9 ns        27.1 ns
// authenticated_binding_request<sha256>/verify                 456.6 ns      429.6 ns       421.4 ns
// authenticated_binding_request<sha256>/write                  402.6 ns      389.9 ns       423.5 ns
// authenticated_binding_request<sha256>/respond                476.8 ns      396.0 ns       418.7 ns
// binding_success<peer_address>/parse                           41.3 ns       41.4 ns        48.8 ns
// binding_success<peer_address>/read                            65.5 ns       60.1 ns        73.4 ns
// binding_success<peer_address>/read content                    54.3 ns       56.8 ns        67.8 ns
// binding_success<peer_address>/verify                         269.6 ns      281.0 ns       297.0 ns
// binding_success<peer_address>/write                          270.1 ns      290.2 ns       324.9 ns
// binding_success<rfc5769_ipv6_address>/parse                   44.0 ns       48.9 ns        56.7 ns
// binding_success<rfc5769_ipv6_address>/read                    61.3 ns       74.2 ns        91.0 ns
// binding_success<rfc5769_ipv6_address>/read content            55.1 ns       63.7 ns        82.2 ns
// binding_success<rfc5769_ipv6_address>/verify                 334.3 ns      353.3 ns       399.2 ns
// binding_success<rfc5769_ipv6_address>/write                  336.1 ns      366.6 ns       454.4 ns
// binding_failure/parse                                         13.9 ns       11.6 ns        14.0 ns
// binding_failure/read                                          29.9 ns       27.7 ns        37.9 ns
// binding_failure/read content                                  24.2 ns       22.8 ns        42.4 ns
// binding_failure/write                                         12.9 ns       19.4 ns        36.2 ns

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
		return turner::message_writer<stun>{buffer, stun::binding::request::type, stun_id}
			.write(stun::binding::request{})
			.finish();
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
		return turner::message_writer<stun>{buffer, stun::binding::request::type, stun_id}
			.write(stun::binding::request{})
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
		return turner::message_writer<stun>{buffer, stun::binding::request::type, stun_id}
			.write(stun::binding::request{})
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
		return turner::message_writer<stun>{buffer, stun::binding::success::type, stun_id}
			.write(stun::software, "test vector")
			.write(stun::binding::success{.xor_mapped_address = Mapped})
			.finish(key(), stun::fingerprint);
	}
};

struct binding_failure
{
	static constexpr auto attributes = turner::attributes<stun::error_code, stun::unknown_attributes>;
	using content = stun::binding::failure;

	[[nodiscard]] static message_result write (std::span<std::byte> buffer) noexcept
	{
		return turner::message_writer<stun>{buffer, stun::binding::failure::type, stun_id}
			.write(stun::binding::failure{
				.error_code = turner::protocol_errc::unknown_attribute,
				.unknown_attributes = turner::attribute_type_list{{0x0024, 0x0025}},
			}).finish();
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
