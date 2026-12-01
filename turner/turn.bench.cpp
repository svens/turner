// Benchmark results
//
// benchmark                               Linux/GCC   macOS/clang   Windows/MSVC
// allocate/parse                            10.8 ns        8.0 ns        12.2 ns
// allocate/read                             21.7 ns       36.9 ns        28.2 ns
// authenticated_allocate<sha1>/parse        28.1 ns       24.5 ns        25.2 ns
// authenticated_allocate<sha1>/read         55.9 ns       60.4 ns        54.4 ns
// authenticated_allocate<sha1>/verify      346.1 ns      338.7 ns       417.1 ns
// authenticated_allocate<sha256>/parse      27.7 ns       25.0 ns        25.9 ns
// authenticated_allocate<sha256>/read       56.1 ns       61.2 ns        52.2 ns
// authenticated_allocate<sha256>/verify    584.2 ns      560.7 ns       612.8 ns
// allocate_success/parse                    21.0 ns       18.4 ns        20.1 ns
// allocate_success/read                     57.3 ns       44.8 ns        59.5 ns
// allocate_success/verify                  264.3 ns      261.3 ns       314.1 ns
// refresh/parse                             24.8 ns       21.4 ns        22.4 ns
// refresh/read                              42.6 ns       39.4 ns        37.7 ns
// refresh/verify                           340.9 ns      337.0 ns       418.5 ns
// send_indication<5>/parse                  14.1 ns       11.4 ns        14.4 ns
// send_indication<5>/read                   29.7 ns       24.3 ns        38.4 ns
// send_indication<payload_size>/parse       14.3 ns       11.0 ns        14.0 ns
// send_indication<payload_size>/read        29.7 ns       23.9 ns        38.2 ns
// data_indication<5>/parse                  13.7 ns       11.8 ns        14.4 ns
// data_indication<5>/read                   30.1 ns       23.7 ns        38.5 ns
// data_indication<payload_size>/parse       14.2 ns       11.8 ns        14.5 ns
// data_indication<payload_size>/read        29.9 ns       24.0 ns        38.9 ns
// create_permission/parse                   24.2 ns       21.5 ns        22.6 ns
// create_permission/read                    53.1 ns       45.3 ns        53.5 ns
// create_permission/verify                 341.7 ns      334.5 ns       411.0 ns
// channel_bind/parse                        27.8 ns       24.4 ns        25.6 ns
// channel_bind/read                         62.5 ns       50.3 ns        62.9 ns
// channel_bind/verify                      345.2 ns      339.7 ns       421.3 ns
// channel_data<5>/parse                      3.5 ns        3.4 ns         3.5 ns
// channel_data<payload_size>/parse           3.2 ns        3.1 ns         3.5 ns

#include <turner/bench.hpp>
#include <turner/attribute.hpp>
#include <turner/integrity.hpp>
#include <turner/session.hpp>
#include <turner/test.hpp>
#include <turner/turn.hpp>
#include <turner/value.hpp>
#include <turner/writer.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using turner::turn;
using turner_bench::owned;
using turner_bench::payload_size;
using turner_bench::sha1;
using turner_bench::sha256;
using turner_bench::written;
using turner_test::peer_address;
using turner_test::stun_id;

struct allocate
{
	static constexpr uint16_t type = 0x0003;
	static constexpr auto attributes = turner::attributes<
		turn::requested_transport,
		turn::requested_address_family,
		turn::lifetime,
		turn::dont_fragment,
		turn::username,
		turn::realm,
		turn::nonce
	>;

	static std::vector<std::byte> make ()
	{
		std::vector<std::byte> buffer(256);
		return written(
			turner::message_writer<turn>{buffer, type, stun_id}
				.write(turn::requested_transport, turner::transport_protocol::udp)
				.finish()
		);
	}
};

template <turner::integrity_algorithm Algorithm>
struct authenticated_allocate
{
	static constexpr uint16_t type = 0x0003;
	static constexpr auto attributes = turner::attributes<
		turn::requested_transport,
		turn::requested_address_family,
		turn::lifetime,
		turn::dont_fragment,
		turn::username,
		turn::realm,
		turn::nonce
	>;

	static turn::integrity_key key ()
	{
		return turner_bench::key<turn, Algorithm>();
	}

	static std::vector<std::byte> make ()
	{
		auto integrity = key();
		std::vector<std::byte> buffer(256);
		return written(
			turner::message_writer<turn>{buffer, type, stun_id}
				.write(turn::requested_transport, turner::transport_protocol::udp)
				.write(turn::lifetime, 600s)
				.write(turn::username, "user")
				.write(turn::realm, "realm")
				.write(turn::nonce, "nonce")
				.finish(integrity)
		);
	}
};

struct allocate_success
{
	static constexpr uint16_t type = 0x0103;
	static constexpr auto attributes = turner::attributes<
		turn::xor_relayed_address,
		turn::lifetime,
		turn::xor_mapped_address
	>;

	static turn::integrity_key key ()
	{
		return turner_bench::key<turn, sha1>();
	}

	static std::vector<std::byte> make ()
	{
		auto integrity = key();
		std::vector<std::byte> buffer(256);
		return written(
			turner::message_writer<turn>{buffer, type, stun_id}
				.write(turn::xor_relayed_address, peer_address)
				.write(turn::lifetime, 600s)
				.write(turn::xor_mapped_address, peer_address)
				.finish(integrity)
		);
	}
};

struct refresh
{
	static constexpr uint16_t type = 0x0004;
	static constexpr auto attributes = turner::attributes<turn::lifetime, turn::username, turn::realm, turn::nonce>;

	static turn::integrity_key key ()
	{
		return turner_bench::key<turn, sha1>();
	}

	static std::vector<std::byte> make ()
	{
		auto integrity = key();
		std::vector<std::byte> buffer(256);
		return written(
			turner::message_writer<turn>{buffer, type, stun_id}
				.write(turn::lifetime, 600s)
				.write(turn::username, "user")
				.write(turn::realm, "realm")
				.write(turn::nonce, "nonce")
				.finish(integrity)
		);
	}
};

template <size_t Size>
struct send_indication
{
	static constexpr uint16_t type = 0x0016;
	static constexpr auto attributes = turner::attributes<turn::xor_peer_address, turn::data>;

	static std::vector<std::byte> make ()
	{
		const std::vector<std::byte> payload(Size);
		std::vector<std::byte> buffer(256 + Size);
		return written(
			turner::message_writer<turn>{buffer, type, stun_id}
				.write(turn::xor_peer_address, peer_address)
				.write(turn::data, payload)
				.finish()
		);
	}
};

template <size_t Size>
struct data_indication
{
	static constexpr auto attributes = turner::attributes<turn::xor_peer_address, turn::data>;

	static std::vector<std::byte> make ()
	{
		std::vector<std::byte> buffer(turn::max_headroom + Size + turn::max_tailroom);
		const auto payload = std::span{buffer}.subspan(turn::max_headroom, Size);
		return owned(turn::make_data_indication(buffer, stun_id, peer_address, payload));
	}
};

struct create_permission
{
	static constexpr uint16_t type = 0x0008;
	static constexpr auto attributes = turner::attributes<
		turn::xor_peer_address,
		turn::username,
		turn::realm,
		turn::nonce
	>;

	static turn::integrity_key key ()
	{
		return turner_bench::key<turn, sha1>();
	}

	static std::vector<std::byte> make ()
	{
		auto integrity = key();
		std::vector<std::byte> buffer(256);
		return written(
			turner::message_writer<turn>{buffer, type, stun_id}
				.write(turn::xor_peer_address, peer_address)
				.write(turn::username, "user")
				.write(turn::realm, "realm")
				.write(turn::nonce, "nonce")
				.finish(integrity)
		);
	}
};

struct channel_bind
{
	static constexpr uint16_t type = 0x0009;
	static constexpr auto attributes = turner::attributes<
		turn::channel_number,
		turn::xor_peer_address,
		turn::username,
		turn::realm,
		turn::nonce
	>;

	static turn::integrity_key key ()
	{
		return turner_bench::key<turn, sha1>();
	}

	static std::vector<std::byte> make ()
	{
		auto integrity = key();
		std::vector<std::byte> buffer(256);
		return written(
			turner::message_writer<turn>{buffer, type, stun_id}
				.write(turn::channel_number, 0x4000)
				.write(turn::xor_peer_address, peer_address)
				.write(turn::username, "user")
				.write(turn::realm, "realm")
				.write(turn::nonce, "nonce")
				.finish(integrity)
		);
	}
};

TEMPLATE_TEST_CASE("turn", "[!benchmark]",
	allocate,
	authenticated_allocate<sha1>,
	authenticated_allocate<sha256>,
	allocate_success,
	refresh,
	send_indication<5>,
	send_indication<payload_size>,
	data_indication<5>,
	data_indication<payload_size>,
	create_permission,
	channel_bind)
{
	auto message = TestType::make();

	BENCHMARK("parse")
	{
		return turn::parse(message, message.size());
	};

	if constexpr (requires { TestType::attributes; })
	{
		BENCHMARK("read")
		{
			return turner_bench::parse<turn>(message).read(TestType::attributes);
		};
	}

	if constexpr (requires { TestType::key(); })
	{
		auto key = TestType::key();
		const auto parsed = turner_bench::parse<turn>(message);
		REQUIRE(parsed.verify(key));

		BENCHMARK("verify")
		{
			return parsed.verify(key);
		};
	}
}

TEMPLATE_TEST_CASE_SIG("turn/channel_data", "[!benchmark]", ((size_t Size), Size), 5, payload_size)
{
	std::vector<std::byte> buffer(4 + Size + turn::max_tailroom);
	const auto payload = std::span{buffer}.subspan(4, Size);
	const auto message = owned(turn::make_channel_data(buffer, 0x4000, payload));

	BENCHMARK("parse")
	{
		return turn::parse_channel_data(message, message.size(), turner::transport::datagram);
	};
}

} // namespace
