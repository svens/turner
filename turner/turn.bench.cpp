// Benchmark results
//
// benchmark                                        Linux/GCC   macOS/clang   Windows/MSVC
// allocate/parse                                     10.4 ns        8.1 ns        12.1 ns
// allocate/read                                      23.4 ns       20.8 ns        28.0 ns
// allocate/read content                              18.8 ns       25.6 ns        29.5 ns
// allocate/write                                      6.0 ns        6.9 ns        11.1 ns
// allocate/respond                                   22.2 ns       34.9 ns        52.3 ns
// authenticated_allocate<sha1>/parse                 27.8 ns       24.3 ns        25.1 ns
// authenticated_allocate<sha1>/read                  56.8 ns       45.8 ns        51.1 ns
// authenticated_allocate<sha1>/read content          57.6 ns       59.3 ns        67.4 ns
// authenticated_allocate<sha1>/verify               348.5 ns      349.9 ns       423.3 ns
// authenticated_allocate<sha1>/write                313.4 ns      328.9 ns       412.9 ns
// authenticated_allocate<sha1>/respond              289.9 ns      278.5 ns       348.8 ns
// authenticated_allocate<sha256>/parse               26.8 ns       25.8 ns        25.7 ns
// authenticated_allocate<sha256>/read                55.8 ns       45.9 ns        53.4 ns
// authenticated_allocate<sha256>/read content        67.1 ns       57.0 ns        66.2 ns
// authenticated_allocate<sha256>/verify             545.2 ns      598.6 ns       608.8 ns
// authenticated_allocate<sha256>/write              567.7 ns      541.8 ns       598.3 ns
// authenticated_allocate<sha256>/respond            443.4 ns      430.7 ns       468.8 ns
// allocate_success/parse                             20.3 ns       18.4 ns        19.4 ns
// allocate_success/read                              64.6 ns       47.6 ns        59.6 ns
// allocate_success/read content                      57.2 ns       40.9 ns        59.4 ns
// allocate_success/verify                           267.0 ns      256.2 ns       312.2 ns
// allocate_success/write                            246.5 ns      248.0 ns       329.6 ns
// refresh/parse                                      22.6 ns       22.0 ns        22.6 ns
// refresh/read                                       46.3 ns       41.4 ns        42.1 ns
// refresh/read content                               51.3 ns       48.9 ns        50.4 ns
// refresh/verify                                    321.0 ns      333.6 ns       419.7 ns
// refresh/write                                     329.8 ns      330.2 ns       406.9 ns
// refresh/respond                                   250.7 ns      257.7 ns       317.5 ns
// send_indication<5>/parse                           14.1 ns       11.8 ns        14.4 ns
// send_indication<5>/read                            33.5 ns       34.2 ns        37.1 ns
// send_indication<5>/read content                    38.9 ns       24.7 ns        41.0 ns
// send_indication<5>/write                           13.4 ns       18.2 ns        32.3 ns
// send_indication<payload_size>/parse                13.6 ns       11.4 ns        15.7 ns
// send_indication<payload_size>/read                 32.0 ns       33.4 ns        37.5 ns
// send_indication<payload_size>/read content         39.8 ns       24.4 ns        43.8 ns
// send_indication<payload_size>/write                24.2 ns       40.0 ns        40.2 ns
// data_indication<5>/parse                           14.1 ns       11.1 ns        15.0 ns
// data_indication<5>/read                            32.6 ns       28.0 ns        37.1 ns
// data_indication<5>/read content                    37.5 ns       25.1 ns        39.4 ns
// data_indication<payload_size>/parse                13.9 ns       11.4 ns        14.8 ns
// data_indication<payload_size>/read                 31.9 ns       28.5 ns        38.9 ns
// data_indication<payload_size>/read content         40.4 ns       25.2 ns        39.4 ns
// create_permission/parse                            24.3 ns       20.3 ns        21.9 ns
// create_permission/read                             57.0 ns       45.1 ns        51.8 ns
// create_permission/read content                     55.6 ns       46.4 ns        59.7 ns
// create_permission/verify                          354.7 ns      318.6 ns       395.4 ns
// create_permission/write                           305.1 ns      320.8 ns       417.3 ns
// create_permission/respond                         268.3 ns      243.0 ns       308.7 ns
// channel_bind/parse                                 28.4 ns       25.9 ns        24.6 ns
// channel_bind/read                                  66.2 ns       50.6 ns        62.0 ns
// channel_bind/read content                          62.4 ns       54.3 ns        65.0 ns
// channel_bind/verify                               364.8 ns      339.4 ns       419.5 ns
// channel_bind/write                                325.9 ns      336.2 ns       396.6 ns
// channel_bind/respond                              269.9 ns      251.3 ns       311.7 ns
// channel_data<5>/parse                               3.1 ns        3.6 ns         4.8 ns
// channel_data<payload_size>/parse                    3.5 ns        3.0 ns         3.4 ns

#include <turner/bench.hpp>
#include <turner/attribute.hpp>
#include <turner/integrity.hpp>
#include <turner/session.hpp>
#include <turner/stun.hpp>
#include <turner/test.hpp>
#include <turner/turn.hpp>
#include <turner/value.hpp>
#include <turner/writer.hpp>
#include <pal/result.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using turner::stun;
using turner::turn;
using turner_bench::owned;
using turner_bench::payload_size;
using turner_bench::sha1;
using turner_bench::sha256;
using turner_test::peer_address;
using turner_test::stun_id;

using message_result = pal::result<std::span<const std::byte>>;

constexpr stun::credentials credentials{.username = "user", .realm = "realm", .nonce = "nonce"};

template <turner::integrity_algorithm Algorithm>
turn::integrity_key &key ()
{
	static auto integrity = turner_bench::key<turn, Algorithm>();
	return integrity;
}

struct allocate
{
	static constexpr size_t buffer_size = 256;
	static constexpr auto attributes = turner::attributes<
		turn::requested_transport,
		turn::dont_fragment,
		turn::lifetime,
		turn::requested_address_family,
		turn::additional_address_family,
		turn::username,
		turn::realm,
		turn::nonce
	>;
	using contents = turner_bench::contents<turn::allocate::request, stun::credentials>;

	[[nodiscard]] static message_result write (std::span<std::byte> buffer) noexcept
	{
		return turner::message_writer<turn>{
			buffer,
			stun_id,
			turn::allocate::request{.requested_transport = turner::transport_protocol::udp}
		}.finish();
	}

	[[nodiscard]] static message_result respond (turner::message_reader<turn> request) noexcept
	{
		constexpr turn::allocate::failure unauthorized{.error_code = turner::protocol_errc::unauthorized};
		return std::move(request).to_response(unauthorized)
			.write(stun::challenge{.realm = "realm", .nonce = "nonce"})
			.finish();
	}
};

template <turner::integrity_algorithm Algorithm>
struct authenticated_allocate
{
	static constexpr size_t buffer_size = 256;
	static constexpr auto attributes = allocate::attributes;
	using contents = allocate::contents;

	static turn::integrity_key &key ()
	{
		return ::key<Algorithm>();
	}

	[[nodiscard]] static message_result write (std::span<std::byte> buffer)
	{
		return turner::message_writer<turn>{
			buffer,
			stun_id,
			turn::allocate::request{
				.requested_transport = turner::transport_protocol::udp,
				.lifetime = 600s,
			}
		}
			.write(credentials)
			.finish(key());
	}

	[[nodiscard]] static message_result respond (turner::message_reader<turn> request)
	{
		return std::move(request).to_response(turn::allocate::success{
			.xor_relayed_address = {peer_address},
			.lifetime = 600s,
			.xor_mapped_address = peer_address,
		}).finish(key());
	}
};

struct allocate_success
{
	static constexpr size_t buffer_size = 256;
	static constexpr auto attributes = turner::attributes<
		turn::xor_relayed_address,
		turn::lifetime,
		turn::xor_mapped_address,
		turn::address_error_code
	>;
	using contents = turner_bench::contents<turn::allocate::success>;

	static turn::integrity_key &key ()
	{
		return ::key<sha1>();
	}

	[[nodiscard]] static message_result write (std::span<std::byte> buffer)
	{
		return turner::message_writer<turn>{
			buffer,
			stun_id,
			turn::allocate::success{
				.xor_relayed_address = {peer_address},
				.lifetime = 600s,
				.xor_mapped_address = peer_address,
			}
		}.finish(key());
	}
};

struct refresh
{
	static constexpr size_t buffer_size = 256;
	static constexpr auto attributes = turner::attributes<
		turn::lifetime,
		turn::requested_address_family,
		turn::username,
		turn::realm,
		turn::nonce
	>;
	using contents = turner_bench::contents<turn::refresh::request, stun::credentials>;

	static turn::integrity_key &key ()
	{
		return ::key<sha1>();
	}

	[[nodiscard]] static message_result write (std::span<std::byte> buffer)
	{
		return turner::message_writer<turn>{buffer, stun_id, turn::refresh::request{.lifetime = 600s}}
			.write(credentials)
			.finish(key());
	}

	[[nodiscard]] static message_result respond (turner::message_reader<turn> request)
	{
		return std::move(request).to_response(turn::refresh::success{.lifetime = 600s}).finish(key());
	}
};

template <size_t Size>
struct send_indication
{
	static constexpr size_t buffer_size = 256 + Size;
	static constexpr auto attributes = turner::attributes<turn::xor_peer_address, turn::data, turn::dont_fragment>;
	using contents = turner_bench::contents<turn::send_indication::indication>;

	static constexpr std::array<std::byte, Size> payload{};

	[[nodiscard]] static message_result write (std::span<std::byte> buffer) noexcept
	{
		return turner::message_writer<turn>{
			buffer,
			stun_id,
			turn::send_indication::indication{.xor_peer_address = peer_address, .data = payload}
		}.finish();
	}
};

template <size_t Size>
struct data_indication
{
	static constexpr auto attributes = turner::attributes<turn::xor_peer_address, turn::data>;
	using contents = turner_bench::contents<turn::data_indication::indication>;

	static std::vector<std::byte> make ()
	{
		std::vector<std::byte> buffer(turn::max_headroom + Size + turn::max_tailroom);
		const auto payload = std::span{buffer}.subspan(turn::max_headroom, Size);
		return owned(turn::make_data_indication(buffer, stun_id, peer_address, payload));
	}
};

struct create_permission
{
	static constexpr size_t buffer_size = 256;
	static constexpr auto attributes = turner::attributes<
		turn::xor_peer_address,
		turn::username,
		turn::realm,
		turn::nonce
	>;
	using contents = turner_bench::contents<turn::create_permission::request, stun::credentials>;

	static turn::integrity_key &key ()
	{
		return ::key<sha1>();
	}

	[[nodiscard]] static message_result write (std::span<std::byte> buffer)
	{
		return turner::message_writer<turn>{
			buffer,
			stun_id,
			turn::create_permission::request{.xor_peer_address = peer_address}
		}
			.write(credentials)
			.finish(key());
	}

	[[nodiscard]] static message_result respond (turner::message_reader<turn> request)
	{
		return std::move(request).to_response(turn::create_permission::success{}).finish(key());
	}
};

struct channel_bind
{
	static constexpr size_t buffer_size = 256;
	static constexpr auto attributes = turner::attributes<
		turn::channel_number,
		turn::xor_peer_address,
		turn::username,
		turn::realm,
		turn::nonce
	>;
	using contents = turner_bench::contents<turn::channel_bind::request, stun::credentials>;

	static turn::integrity_key &key ()
	{
		return ::key<sha1>();
	}

	[[nodiscard]] static message_result write (std::span<std::byte> buffer)
	{
		return turner::message_writer<turn>{
			buffer,
			stun_id,
			turn::channel_bind::request{
				.channel_number = uint16_t{0x4000},
				.xor_peer_address = peer_address,
			}
		}
			.write(credentials)
			.finish(key());
	}

	[[nodiscard]] static message_result respond (turner::message_reader<turn> request)
	{
		return std::move(request).to_response(turn::channel_bind::success{}).finish(key());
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
	constexpr bool writes = requires { &TestType::write; };
	std::vector<std::byte> buffer;
	auto message = [&]
	{
		if constexpr (writes)
		{
			buffer.resize(TestType::buffer_size);
			return turner_bench::written(TestType::write(buffer));
		}
		else
		{
			return TestType::make();
		}
	}();

	BENCHMARK("parse")
	{
		return turn::parse(message, message.size());
	};

	BENCHMARK("read")
	{
		return turner_bench::parse<turn>(message).read(TestType::attributes);
	};

	BENCHMARK("read content")
	{
		return TestType::contents::read(turner_bench::parse<turn>(message));
	};

	if constexpr (requires { TestType::key(); })
	{
		auto &key = TestType::key();
		const auto parsed = turner_bench::parse<turn>(message);
		REQUIRE(parsed.verify(key));

		BENCHMARK("verify")
		{
			return parsed.verify(key);
		};
	}

	if constexpr (writes)
	{
		BENCHMARK("write")
		{
			return TestType::write(buffer);
		};
	}

	if constexpr (requires { &TestType::respond; })
	{
		std::vector<std::byte> working(256);
		const auto respond = [&]
		{
			std::ranges::copy(message, working.begin());
			return TestType::respond(turn::parse(working, message.size()).value());
		};
		REQUIRE(respond());

		BENCHMARK("respond")
		{
			return respond();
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
