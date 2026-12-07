// Benchmark results
//
// benchmark                                   Linux/GCC   macOS/clang   Windows/MSVC
// allocate/parse                                 6.9 ns        8.9 ns         7.6 ns
// allocate/read                                 27.0 ns       32.3 ns        40.8 ns
// authenticated_allocate<sha1>/parse             9.4 ns       12.6 ns        11.6 ns
// authenticated_allocate<sha1>/read             34.5 ns       36.8 ns        37.5 ns
// authenticated_allocate<sha1>/verify          327.6 ns      331.8 ns       413.6 ns
// authenticated_allocate<sha256>/parse           9.4 ns       13.1 ns        11.8 ns
// authenticated_allocate<sha256>/read           34.7 ns       36.4 ns        37.5 ns
// authenticated_allocate<sha256>/verify        568.2 ns      562.2 ns       605.0 ns
// send_request<3, sha1>/parse                   15.5 ns       19.4 ns        15.9 ns
// send_request<3, sha1>/read                    76.9 ns       69.0 ns        69.9 ns
// send_request<3, sha1>/verify                 409.7 ns      398.7 ns       524.4 ns
// send_request<payload_size, sha1>/parse        15.5 ns       19.3 ns        15.9 ns
// send_request<payload_size, sha1>/read         76.4 ns       69.7 ns        69.8 ns
// send_request<payload_size, sha1>/verify     1463.9 ns     1446.2 ns      2346.2 ns
// send_request<payload_size, sha256>/parse      17.1 ns       19.3 ns        18.1 ns
// send_request<payload_size, sha256>/read       77.4 ns       69.0 ns        73.0 ns
// send_request<payload_size, sha256>/verify   2983.9 ns     3054.5 ns      3588.3 ns
// data_indication<3>/parse                       6.0 ns        6.6 ns         6.6 ns
// data_indication<3>/read                       28.4 ns       24.9 ns        28.8 ns
// data_indication<payload_size>/parse            5.7 ns        6.6 ns         6.5 ns
// data_indication<payload_size>/read            27.2 ns       24.9 ns        29.1 ns
// set_active_destination/parse                  13.6 ns       17.6 ns        14.4 ns
// set_active_destination/read                   65.5 ns       59.8 ns        63.4 ns
// set_active_destination/verify                408.5 ns      413.7 ns       514.7 ns
// tcp_allocate/parse                            13.8 ns       16.0 ns        14.3 ns
// tcp_data/parse                                 2.0 ns        2.7 ns         3.0 ns
// mturn_data<3>/parse                            2.7 ns        3.0 ns         2.8 ns
// mturn_data<payload_size>/parse                 2.6 ns        2.6 ns         2.7 ns

#include <turner/bench.hpp>
#include <turner/attribute.hpp>
#include <turner/integrity.hpp>
#include <turner/msturn.hpp>
#include <turner/test.hpp>
#include <turner/writer.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace
{

using turner::msturn;
using turner_bench::owned;
using turner_bench::payload_size;
using turner_bench::sha1;
using turner_bench::sha256;
using turner_bench::written;
using turner_test::msturn_id;
using turner_test::peer_address;

struct allocate
{
	static constexpr uint16_t type = 0x0003;
	static constexpr auto attributes = turner::attributes<
		msturn::ms_version,
		msturn::ms_service_quality,
		msturn::lifetime,
		msturn::requested_address_family,
		msturn::username,
		msturn::realm,
		msturn::nonce
	>;

	static std::vector<std::byte> make ()
	{
		std::vector<std::byte> buffer(256);
		return written(
			turner::message_writer<msturn>{buffer, msturn_id, type}
				.write(msturn::ms_version, msturn::protocol_version::v4)
				.write(
					msturn::ms_service_quality,
					{
						.stream = msturn::stream_type::audio,
						.quality = msturn::delivery::best_effort,
					}
				)
				.write(msturn::username, "alice")
				.finish()
		);
	}
};

template <turner::integrity_algorithm Algorithm>
struct authenticated_allocate
{
	static constexpr uint16_t type = 0x0003;
	static constexpr auto attributes = turner::attributes<
		msturn::ms_version,
		msturn::ms_service_quality,
		msturn::lifetime,
		msturn::requested_address_family,
		msturn::username,
		msturn::realm,
		msturn::nonce
	>;

	static msturn::integrity_key key ()
	{
		return turner_bench::key<msturn, Algorithm>();
	}

	static std::vector<std::byte> make ()
	{
		auto integrity = key();
		std::vector<std::byte> buffer(256);
		return written(
			turner::message_writer<msturn>{buffer, msturn_id, type}
				.write(msturn::ms_version, msturn::protocol_version::v4)
				.write(msturn::username, "user")
				.write(msturn::realm, "realm")
				.write(msturn::nonce, "nonce")
				.finish(integrity)
		);
	}
};

template <size_t Size, turner::integrity_algorithm Algorithm>
struct send_request
{
	static constexpr uint16_t type = 0x0004;
	static constexpr auto attributes = turner::attributes<
		msturn::ms_version,
		msturn::ms_sequence_number,
		msturn::destination_address,
		msturn::data,
		msturn::username,
		msturn::realm,
		msturn::nonce
	>;

	static msturn::integrity_key key ()
	{
		return turner_bench::key<msturn, Algorithm>();
	}

	static std::vector<std::byte> make ()
	{
		auto integrity = key();
		const std::vector<std::byte> payload(Size);
		std::vector<std::byte> buffer(256 + Size);
		return written(
			turner::message_writer<msturn>{buffer, msturn_id, type}
				.write(msturn::ms_version, msturn::protocol_version::v4)
				.write(msturn::ms_sequence_number, {.connection_id = {}, .sequence = 1})
				.write(msturn::destination_address, peer_address)
				.write(msturn::data, payload)
				.write(msturn::username, "user")
				.write(msturn::realm, "realm")
				.write(msturn::nonce, "nonce")
				.finish(integrity)
		);
	}
};

template <size_t Size>
struct data_indication
{
	static constexpr auto attributes = turner::attributes<msturn::remote_address, msturn::data>;

	static std::vector<std::byte> make ()
	{
		constexpr size_t headroom = msturn::max_headroom - msturn::frame_header_size;
		std::vector<std::byte> buffer(headroom + Size + msturn::max_tailroom);
		const auto payload = std::span{buffer}.subspan(headroom, Size);
		return owned(msturn::make_data_indication(buffer, msturn_id, peer_address, payload));
	}
};

struct set_active_destination
{
	static constexpr uint16_t type = 0x0006;
	static constexpr auto attributes = turner::attributes<
		msturn::ms_version,
		msturn::ms_sequence_number,
		msturn::destination_address,
		msturn::username,
		msturn::realm,
		msturn::nonce
	>;

	static msturn::integrity_key key ()
	{
		return turner_bench::key<msturn, sha1>();
	}

	static std::vector<std::byte> make ()
	{
		auto integrity = key();
		std::vector<std::byte> buffer(256);
		return written(
			turner::message_writer<msturn>{buffer, msturn_id, type}
				.write(msturn::ms_version, msturn::protocol_version::v4)
				.write(msturn::ms_sequence_number, {.connection_id = {}, .sequence = 1})
				.write(msturn::destination_address, peer_address)
				.write(msturn::username, "user")
				.write(msturn::realm, "realm")
				.write(msturn::nonce, "nonce")
				.finish(integrity)
		);
	}
};

TEMPLATE_TEST_CASE("msturn", "[!benchmark]",
	allocate,
	authenticated_allocate<sha1>,
	authenticated_allocate<sha256>,
	(send_request<3, sha1>),
	(send_request<payload_size, sha1>),
	(send_request<payload_size, sha256>),
	data_indication<3>,
	data_indication<payload_size>,
	set_active_destination)
{
	auto message = TestType::make();

	BENCHMARK("parse")
	{
		return msturn::parse(message, message.size());
	};

	if constexpr (requires { TestType::attributes; })
	{
		BENCHMARK("read")
		{
			return turner_bench::parse<msturn>(message).read(TestType::attributes);
		};
	}

	if constexpr (requires { TestType::key(); })
	{
		auto key = TestType::key();
		const auto parsed = turner_bench::parse<msturn>(message);
		REQUIRE(parsed.verify(key));

		BENCHMARK("verify")
		{
			return parsed.verify(key);
		};
	}
}

TEST_CASE("msturn/tcp_allocate", "[!benchmark]")
{
	auto key = turner_bench::key<msturn, sha1>();
	std::vector<std::byte> buffer(256);
	const auto allocate = turner::message_writer<msturn>{
		std::span{buffer}.subspan(msturn::frame_header_size),
		msturn_id,
		0x0003
	}
		.write(msturn::ms_version, msturn::protocol_version::v4)
		.write(msturn::username, "user")
		.write(msturn::realm, "realm")
		.write(msturn::nonce, "nonce")
		.finish(key)
	;
	REQUIRE(allocate);
	auto message = owned(msturn::make_frame(buffer, msturn::frame_kind::control, *allocate));

	BENCHMARK("parse")
	{
		const auto frame = msturn::parse_frame(message, message.size()).value();
		return msturn::parse(std::span{message}.subspan(msturn::frame_header_size), frame.payload().size());
	};
}

TEST_CASE("msturn/tcp_data", "[!benchmark]")
{
	std::vector<std::byte> buffer(msturn::frame_header_size + payload_size);
	const auto payload = std::span{buffer}.subspan(msturn::frame_header_size);
	const auto message = owned(msturn::make_frame(buffer, msturn::frame_kind::data, payload));

	BENCHMARK("parse")
	{
		return msturn::parse_frame(message, message.size());
	};
}

TEMPLATE_TEST_CASE_SIG("msturn/mturn_data", "[!benchmark]", ((size_t Size), Size), 3, payload_size)
{
	constexpr std::array<std::byte, 8> session_id{};
	std::vector<std::byte> buffer(msturn::mturn_header_size + Size);
	const auto payload = std::span{buffer}.subspan(msturn::mturn_header_size);
	const auto message = owned(msturn::make_mturn_data(buffer, session_id, payload));

	BENCHMARK("parse")
	{
		return msturn::parse_mturn_data(message, message.size());
	};
}

} // namespace
