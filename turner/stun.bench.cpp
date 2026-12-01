// Benchmark results
//
// benchmark                                      Linux/GCC   macOS/clang   Windows/MSVC
// binding_request/parse                             5.8 ns        5.9 ns        10.1 ns
// binding_request_fingerprint/parse                20.0 ns       18.0 ns        27.5 ns
// authenticated_binding_request<sha1>/parse        14.2 ns       12.2 ns        14.2 ns
// authenticated_binding_request<sha1>/read         18.6 ns       15.1 ns        26.9 ns
// authenticated_binding_request<sha1>/verify      274.9 ns      261.2 ns       312.5 ns
// authenticated_binding_request<sha256>/parse      14.1 ns       12.8 ns        14.4 ns
// authenticated_binding_request<sha256>/read       18.6 ns       16.0 ns        26.3 ns
// authenticated_binding_request<sha256>/verify    432.0 ns      428.7 ns       445.0 ns
// binding_success<peer_address>/parse              41.0 ns       40.5 ns        50.2 ns
// binding_success<peer_address>/read               55.2 ns       63.9 ns        74.9 ns
// binding_success<peer_address>/verify            268.8 ns      271.8 ns       318.5 ns
// binding_success<ipv6_address>/parse              45.9 ns       49.8 ns        61.3 ns
// binding_success<ipv6_address>/read               64.7 ns       75.8 ns        90.0 ns
// binding_success<ipv6_address>/verify            337.4 ns      340.1 ns       429.0 ns

#include <turner/bench.hpp>
#include <turner/attribute.hpp>
#include <turner/integrity.hpp>
#include <turner/stun.hpp>
#include <turner/test.hpp>
#include <turner/value.hpp>
#include <turner/writer.hpp>
#include <pal/net/ip/address_v6.hpp>
#include <pal/net/ip/port_type.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace
{

using turner::stun;
using turner_bench::sha1;
using turner_bench::sha256;
using turner_bench::written;
using turner_test::peer_address;
using turner_test::stun_id;

constexpr turner::transport_address ipv6_address
{
	pal::net::ip::address_v6{
		pal::net::ip::address_v6::bytes_type{
			0x20, 0x01, 0x0d, 0xb8, 0x12, 0x34, 0x56, 0x78, 0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77
		}
	},
	pal::net::ip::port_type{32853},
};

struct binding_request
{
	static constexpr uint16_t type = 0x0001;

	static std::vector<std::byte> make ()
	{
		std::vector<std::byte> buffer(256);
		return written(turner::message_writer<stun>{buffer, type, stun_id}.finish());
	}
};

struct binding_request_fingerprint
{
	static constexpr uint16_t type = 0x0001;

	static std::vector<std::byte> make ()
	{
		std::vector<std::byte> buffer(256);
		return written(turner::message_writer<stun>{buffer, type, stun_id}.finish(stun::fingerprint));
	}
};

template <turner::integrity_algorithm Algorithm>
struct authenticated_binding_request
{
	static constexpr uint16_t type = 0x0001;
	static constexpr auto attributes = turner::attributes<stun::username>;

	static stun::integrity_key key ()
	{
		return turner_bench::key<stun, Algorithm>();
	}

	static std::vector<std::byte> make ()
	{
		auto integrity = key();
		std::vector<std::byte> buffer(256);
		return written(
			turner::message_writer<stun>{buffer, type, stun_id}
				.write(stun::username, "user")
				.finish(integrity)
		);
	}
};

template <const turner::transport_address &Mapped>
struct binding_success
{
	static constexpr uint16_t type = 0x0101;
	static constexpr auto attributes = turner::attributes<stun::xor_mapped_address, stun::software>;

	static stun::integrity_key key ()
	{
		return turner_bench::key<stun, sha1>();
	}

	static std::vector<std::byte> make ()
	{
		auto integrity = key();
		std::vector<std::byte> buffer(256);
		return written(
			turner::message_writer<stun>{buffer, type, stun_id}
				.write(stun::software, "test vector")
				.write(stun::xor_mapped_address, Mapped)
				.finish(integrity, stun::fingerprint)
		);
	}
};

TEMPLATE_TEST_CASE("stun", "[!benchmark]",
	binding_request,
	binding_request_fingerprint,
	authenticated_binding_request<sha1>,
	authenticated_binding_request<sha256>,
	binding_success<peer_address>,
	binding_success<ipv6_address>)
{
	auto message = TestType::make();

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

	if constexpr (requires { TestType::key(); })
	{
		auto key = TestType::key();
		const auto parsed = turner_bench::parse<stun>(message);
		REQUIRE(parsed.verify(key));

		BENCHMARK("verify")
		{
			return parsed.verify(key);
		};
	}
}

} // namespace
