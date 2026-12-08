// Benchmark results
//
// benchmark                                               Linux/GCC   macOS/clang   Windows/MSVC
// binding_request/parse                                      5.1 ns        5.8 ns         9.5 ns
// binding_request/write                                      2.6 ns        1.7 ns         6.6 ns
// binding_request/respond                                   11.0 ns       15.8 ns        35.7 ns
// binding_request_fingerprint/parse                         19.6 ns       16.0 ns        24.9 ns
// binding_request_fingerprint/write                         12.1 ns       10.5 ns        33.2 ns
// binding_request_fingerprint/respond                       38.2 ns       39.2 ns        77.3 ns
// authenticated_binding_request<sha1>/parse                 12.7 ns       12.4 ns        13.8 ns
// authenticated_binding_request<sha1>/read                  19.4 ns       18.9 ns        27.3 ns
// authenticated_binding_request<sha1>/read content          16.7 ns       18.7 ns        24.1 ns
// authenticated_binding_request<sha1>/verify               259.0 ns      253.9 ns       299.0 ns
// authenticated_binding_request<sha1>/write                227.5 ns      237.2 ns       279.9 ns
// authenticated_binding_request<sha1>/respond              250.3 ns      251.1 ns       318.8 ns
// authenticated_binding_request<sha256>/parse               12.5 ns       13.0 ns        14.0 ns
// authenticated_binding_request<sha256>/read                20.1 ns       18.3 ns        28.1 ns
// authenticated_binding_request<sha256>/read content        18.8 ns       19.1 ns        24.6 ns
// authenticated_binding_request<sha256>/verify             451.8 ns      426.5 ns       449.7 ns
// authenticated_binding_request<sha256>/write              372.1 ns      391.8 ns       391.8 ns
// authenticated_binding_request<sha256>/respond            422.9 ns      404.3 ns       428.9 ns
// binding_success<peer_address>/parse                       39.2 ns       40.4 ns        47.8 ns
// binding_success<peer_address>/read                        58.3 ns       48.5 ns        70.0 ns
// binding_success<peer_address>/read content                53.8 ns       54.2 ns        68.3 ns
// binding_success<peer_address>/verify                     273.8 ns      260.1 ns       310.9 ns
// binding_success<peer_address>/write                      266.9 ns      260.4 ns       339.1 ns
// binding_success<rfc5769_ipv6_address>/parse               46.3 ns       49.3 ns        62.5 ns
// binding_success<rfc5769_ipv6_address>/read                58.0 ns       61.3 ns        88.0 ns
// binding_success<rfc5769_ipv6_address>/read content        52.5 ns       64.8 ns        85.2 ns
// binding_success<rfc5769_ipv6_address>/verify             340.6 ns      333.5 ns       405.2 ns
// binding_success<rfc5769_ipv6_address>/write              364.9 ns      355.2 ns       473.4 ns
// binding_failure/parse                                     14.8 ns       10.6 ns        14.2 ns
// binding_failure/read                                      33.6 ns       31.2 ns        44.5 ns
// binding_failure/read content                              29.0 ns       32.9 ns        41.5 ns
// binding_failure/write                                     11.8 ns       11.6 ns        36.5 ns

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
	static constexpr auto attributes = turner::attributes<stun::xor_mapped_address>;
	using contents = turner_bench::contents<stun::binding::success>;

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
	static constexpr auto attributes = turner::attributes<
		stun::error_code,
		stun::unknown_attributes,
		stun::alternate_server,
		stun::alternate_domain
	>;
	using contents = turner_bench::contents<stun::binding::failure, stun::error_details>;

	[[nodiscard]] static message_result write (std::span<std::byte> buffer) noexcept
	{
		return turner::message_writer<stun>{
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
