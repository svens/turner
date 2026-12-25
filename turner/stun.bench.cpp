// Benchmark results
//
// benchmark                                               Linux/GCC   macOS/clang   Windows/MSVC
// binding_request/parse                                      5.3 ns        5.8 ns        10.0 ns
// binding_request/write                                      2.8 ns        1.7 ns         6.8 ns
// binding_request/respond                                   11.4 ns       15.6 ns        35.4 ns
// binding_request_fingerprint/parse                         19.9 ns       16.6 ns        26.0 ns
// binding_request_fingerprint/write                         12.9 ns       11.9 ns        33.8 ns
// binding_request_fingerprint/respond                       38.8 ns       38.8 ns        80.2 ns
// authenticated_binding_request<sha1>/parse                 13.3 ns       10.4 ns        14.0 ns
// authenticated_binding_request<sha1>/read                  20.8 ns       18.8 ns        29.7 ns
// authenticated_binding_request<sha1>/read content          16.6 ns       16.9 ns        24.6 ns
// authenticated_binding_request<sha1>/verify               274.2 ns      266.7 ns       310.6 ns
// authenticated_binding_request<sha1>/write                234.4 ns      247.2 ns       279.5 ns
// authenticated_binding_request<sha1>/respond              265.8 ns      253.6 ns       343.8 ns
// authenticated_binding_request<sha256>/parse               12.3 ns       12.0 ns        14.3 ns
// authenticated_binding_request<sha256>/read                20.5 ns       19.0 ns        29.2 ns
// authenticated_binding_request<sha256>/read content        16.7 ns       17.8 ns        24.5 ns
// authenticated_binding_request<sha256>/verify             469.3 ns      430.8 ns       453.3 ns
// authenticated_binding_request<sha256>/write              400.6 ns      391.7 ns       402.4 ns
// authenticated_binding_request<sha256>/respond            430.7 ns      423.1 ns       439.4 ns
// binding_success<peer_address>/parse                       41.9 ns       39.8 ns        49.9 ns
// binding_success<peer_address>/read                        61.3 ns       48.8 ns        70.7 ns
// binding_success<peer_address>/read content                65.7 ns       52.8 ns        79.2 ns
// binding_success<peer_address>/verify                     281.3 ns      251.7 ns       311.2 ns
// binding_success<peer_address>/write                      267.0 ns      275.6 ns       352.0 ns
// binding_success<rfc5769_ipv6_address>/parse               43.6 ns       50.5 ns        62.6 ns
// binding_success<rfc5769_ipv6_address>/read                56.1 ns       60.0 ns        85.2 ns
// binding_success<rfc5769_ipv6_address>/read content        56.3 ns       67.2 ns        85.9 ns
// binding_success<rfc5769_ipv6_address>/verify             337.9 ns      342.6 ns       466.4 ns
// binding_success<rfc5769_ipv6_address>/write              350.2 ns      368.3 ns       466.2 ns
// binding_failure/parse                                     14.2 ns       10.9 ns        16.3 ns
// binding_failure/read                                      31.6 ns       32.5 ns        44.7 ns
// binding_failure/read content                              29.9 ns       30.2 ns        42.4 ns
// binding_failure/write                                     13.1 ns       11.6 ns        38.7 ns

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
			.finish(stun::fingerprint)
		;
	}

	[[nodiscard]] static message_result respond (turner::message_reader<stun> request) noexcept
	{
		return std::move(request).to_response(success).finish(stun::fingerprint);
	}
};

template <turner::integrity_algorithm Algorithm>
struct authenticated_binding_request
{
	static constexpr auto attributes = turner::attributes<stun::username, stun::realm, stun::nonce>;
	using contents = turner_bench::contents<stun::credentials>;

	static stun::integrity_key &key ()
	{
		static auto integrity = turner_bench::key<stun, Algorithm>();
		return integrity;
	}

	[[nodiscard]] static message_result write (std::span<std::byte> buffer)
	{
		return turner::message_writer<stun>{buffer, stun_id, stun::binding::request{}}
			.write(stun::credentials{.username = "user"})
			.finish(key())
		;
	}

	[[nodiscard]] static message_result respond (turner::message_reader<stun> request)
	{
		return std::move(request).to_response(success).finish(key());
	}
};

template <const turner::transport_address &Mapped>
struct binding_success
{
	static constexpr auto attributes = turner::attributes<stun::xor_mapped_address, stun::mapped_address>;
	using contents = turner_bench::contents<stun::binding::success>;

	static stun::integrity_key &key ()
	{
		static auto integrity = turner_bench::key<stun, sha1>();
		return integrity;
	}

	[[nodiscard]] static message_result write (std::span<std::byte> buffer)
	{
		return turner::message_writer<stun>
		{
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
	static constexpr auto attributes = turner::attributes<
		stun::error_code,
		stun::unknown_attributes,
		stun::alternate_server,
		stun::alternate_domain
	>;
	using contents = turner_bench::contents<stun::binding::failure, stun::error_details>;

	[[nodiscard]] static message_result write (std::span<std::byte> buffer) noexcept
	{
		return turner::message_writer<stun>
		{
			buffer,
			stun_id,
			stun::binding::failure{.error_code = turner::protocol_errc::unknown_attribute}
		}
		.write(stun::error_details{.unknown_attributes = turner::attribute_type_list{{0x0024, 0x0025}}})
		.finish();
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

	if constexpr (requires { typename TestType::contents; })
	{
		BENCHMARK("read content")
		{
			return TestType::contents::read(turner_bench::parse<stun>(message));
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
