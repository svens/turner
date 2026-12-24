// Benchmark results
//
// benchmark                                        Linux/GCC   macOS/clang   Windows/MSVC
// allocate/parse                                     10.9 ns        7.9 ns        12.4 ns
// allocate/read                                      28.1 ns       21.7 ns        28.4 ns
// allocate/read content                              20.6 ns       20.9 ns        28.5 ns
// allocate/write                                      6.3 ns        6.8 ns        11.3 ns
// allocate/respond                                   21.9 ns       34.6 ns        53.2 ns
// authenticated_allocate<sha1>/parse                 25.9 ns       20.0 ns        27.3 ns
// authenticated_allocate<sha1>/read                  63.4 ns       45.3 ns        52.1 ns
// authenticated_allocate<sha1>/read content          64.6 ns       50.7 ns        66.0 ns
// authenticated_allocate<sha1>/verify               348.8 ns      337.3 ns       442.2 ns
// authenticated_allocate<sha1>/write                340.4 ns      326.8 ns       419.3 ns
// authenticated_allocate<sha1>/respond              290.7 ns      277.4 ns       361.8 ns
// authenticated_allocate<sha256>/parse               26.3 ns       22.3 ns        27.2 ns
// authenticated_allocate<sha256>/read                64.3 ns       44.9 ns        52.3 ns
// authenticated_allocate<sha256>/read content        60.7 ns       51.3 ns        65.5 ns
// authenticated_allocate<sha256>/verify             589.1 ns      577.3 ns       584.2 ns
// authenticated_allocate<sha256>/write              536.9 ns      540.3 ns       575.2 ns
// authenticated_allocate<sha256>/respond            438.3 ns      424.2 ns       511.9 ns
// allocate_success/parse                             20.5 ns       15.1 ns        20.0 ns
// allocate_success/read                              64.5 ns       45.6 ns        64.0 ns
// allocate_success/read content                      60.9 ns       50.6 ns        59.3 ns
// allocate_success/verify                           250.4 ns      256.6 ns       314.5 ns
// allocate_success/write                            257.6 ns      247.9 ns       325.7 ns
// refresh/parse                                      24.1 ns       17.8 ns        23.2 ns
// refresh/read                                       48.2 ns       39.6 ns        42.3 ns
// refresh/read content                               48.7 ns       40.1 ns        52.1 ns
// refresh/verify                                    337.3 ns      340.6 ns       422.5 ns
// refresh/write                                     326.9 ns      333.4 ns       425.1 ns
// refresh/respond                                   277.7 ns      268.4 ns       335.7 ns
// send_indication<5>/parse                           14.2 ns       11.1 ns        14.5 ns
// send_indication<5>/read                            40.1 ns       33.0 ns        37.1 ns
// send_indication<5>/read content                    39.1 ns       24.7 ns        41.9 ns
// send_indication<5>/write                           13.9 ns       17.9 ns        32.3 ns
// send_indication<payload_size>/parse                14.1 ns       10.1 ns        14.1 ns
// send_indication<payload_size>/read                 40.4 ns       32.5 ns        38.6 ns
// send_indication<payload_size>/read content         38.9 ns       25.1 ns        40.5 ns
// send_indication<payload_size>/write                23.8 ns       32.7 ns        41.5 ns
// data_indication<5>/parse                           14.3 ns       13.0 ns        14.2 ns
// data_indication<5>/read                            38.4 ns       28.4 ns        37.9 ns
// data_indication<5>/read content                    39.3 ns       25.4 ns        40.0 ns
// data_indication<payload_size>/parse                13.3 ns       13.3 ns        14.2 ns
// data_indication<payload_size>/read                 38.7 ns       28.1 ns        37.7 ns
// data_indication<payload_size>/read content         37.2 ns       23.8 ns        38.3 ns
// create_permission/parse                            24.6 ns       18.1 ns        22.5 ns
// create_permission/read                             55.5 ns       45.5 ns        50.1 ns
// create_permission/read content                     58.9 ns       41.5 ns        58.7 ns
// create_permission/verify                          356.7 ns      330.3 ns       446.9 ns
// create_permission/write                           340.2 ns      337.0 ns       422.5 ns
// create_permission/respond                         270.2 ns      259.8 ns       315.1 ns
// channel_bind/parse                                 28.9 ns       20.5 ns        25.6 ns
// channel_bind/read                                  62.7 ns       49.6 ns        64.5 ns
// channel_bind/read content                          66.8 ns       46.9 ns        64.9 ns
// channel_bind/verify                               335.1 ns      329.3 ns       411.1 ns
// channel_bind/write                                322.9 ns      320.5 ns       453.1 ns
// channel_bind/respond                              275.6 ns      258.3 ns       323.9 ns
// channel_data<5>/parse                               3.2 ns        3.1 ns         3.4 ns
// channel_data<payload_size>/parse                    3.4 ns        3.2 ns         3.6 ns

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
		return turner::message_writer<turn>
		{
			buffer,
			stun_id,
			turn::allocate::request{.requested_transport = turner::transport_protocol::udp}
		}
		.finish();
	}

	[[nodiscard]] static message_result respond (turner::message_reader<turn> request) noexcept
	{
		constexpr turn::allocate::failure unauthorized{.error_code = turner::protocol_errc::unauthorized};
		return std::move(request).to_response(unauthorized)
			.write(stun::challenge{.realm = "realm", .nonce = "nonce"})
			.finish()
		;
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
		return turner::message_writer<turn>
		{
			buffer,
			stun_id,
			turn::allocate::request
			{
				.requested_transport = turner::transport_protocol::udp,
				.lifetime = 600s,
			}
		}
		.write(credentials)
		.finish(key());
	}

	[[nodiscard]] static message_result respond (turner::message_reader<turn> request)
	{
		return std::move(request).to_response(turn::allocate::success
		{
			.xor_relayed_address = {peer_address},
			.lifetime = 600s,
			.xor_mapped_address = peer_address,
		})
		.finish(key());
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
		return turner::message_writer<turn>
		{
			buffer,
			stun_id,
			turn::allocate::success
			{
				.xor_relayed_address = {peer_address},
				.lifetime = 600s,
				.xor_mapped_address = peer_address,
			}
		}
		.finish(key());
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
			.finish(key())
		;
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
		return turner::message_writer<turn>
		{
			buffer,
			stun_id,
			turn::send_indication::indication{.xor_peer_address = peer_address, .data = payload}
		}
		.finish();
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
		return turner::message_writer<turn>
		{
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
		return turner::message_writer<turn>
		{
			buffer,
			stun_id,
			turn::channel_bind::request
			{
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
