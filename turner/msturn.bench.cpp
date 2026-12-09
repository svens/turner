// Benchmark results
//
// benchmark                                         Linux/GCC   macOS/clang   Windows/MSVC
// allocate/parse                                       6.3 ns        6.9 ns         8.2 ns
// allocate/read                                       32.0 ns       23.6 ns        45.5 ns
// allocate/read content                               39.6 ns       27.1 ns        36.2 ns
// allocate/write                                      12.4 ns       26.4 ns        20.6 ns
// allocate/respond                                    26.1 ns       19.5 ns        55.1 ns
// authenticated_allocate<sha1>/parse                   9.0 ns        9.6 ns        11.3 ns
// authenticated_allocate<sha1>/read                   41.0 ns       31.6 ns        45.1 ns
// authenticated_allocate<sha1>/read content           45.1 ns       33.8 ns        43.9 ns
// authenticated_allocate<sha1>/verify                340.8 ns      336.2 ns       392.1 ns
// authenticated_allocate<sha1>/write                 328.0 ns      354.8 ns       412.6 ns
// authenticated_allocate<sha1>/respond               352.7 ns      372.6 ns       464.7 ns
// authenticated_allocate<sha256>/parse                 8.7 ns        9.5 ns        12.0 ns
// authenticated_allocate<sha256>/read                 41.2 ns       31.3 ns        44.3 ns
// authenticated_allocate<sha256>/read content         49.1 ns       40.0 ns        46.9 ns
// authenticated_allocate<sha256>/verify              563.8 ns      569.9 ns       612.6 ns
// authenticated_allocate<sha256>/write               572.4 ns      571.5 ns       610.2 ns
// authenticated_allocate<sha256>/respond             561.8 ns      559.0 ns       657.1 ns
// allocate_success/parse                              10.4 ns       11.7 ns        12.8 ns
// allocate_success/read                               77.9 ns       56.9 ns        71.4 ns
// allocate_success/read content                       61.3 ns       43.3 ns        54.1 ns
// allocate_success/verify                            430.0 ns      389.2 ns       537.4 ns
// allocate_success/write                             426.1 ns      398.9 ns       552.9 ns
// send_request<3, sha1>/parse                         14.4 ns       15.8 ns        15.9 ns
// send_request<3, sha1>/read                          72.2 ns       74.0 ns        71.2 ns
// send_request<3, sha1>/read content                  79.5 ns       54.6 ns        78.0 ns
// send_request<3, sha1>/verify                       416.1 ns      424.5 ns       506.9 ns
// send_request<3, sha1>/write                        431.2 ns      433.4 ns       577.0 ns
// send_request<payload_size, sha1>/parse              17.2 ns       16.3 ns        16.2 ns
// send_request<payload_size, sha1>/read               76.4 ns       72.3 ns        71.7 ns
// send_request<payload_size, sha1>/read content       84.4 ns       53.7 ns        81.3 ns
// send_request<payload_size, sha1>/verify           1466.7 ns     1431.1 ns      2340.6 ns
// send_request<payload_size, sha1>/write            1485.8 ns     1395.8 ns      2414.1 ns
// send_request<payload_size, sha256>/parse            15.7 ns       16.0 ns        16.1 ns
// send_request<payload_size, sha256>/read             66.8 ns       75.6 ns        71.6 ns
// send_request<payload_size, sha256>/read content     85.4 ns       57.8 ns        85.8 ns
// send_request<payload_size, sha256>/verify         3278.4 ns     3112.0 ns      3552.7 ns
// send_request<payload_size, sha256>/write          2967.1 ns     2950.5 ns      3676.8 ns
// data_indication<3>/parse                             5.5 ns        5.8 ns         7.2 ns
// data_indication<3>/read                             27.8 ns       26.3 ns        29.1 ns
// data_indication<3>/read content                     29.2 ns       17.4 ns        29.2 ns
// data_indication<payload_size>/parse                  5.7 ns        5.8 ns         7.1 ns
// data_indication<payload_size>/read                  27.9 ns       25.5 ns        28.9 ns
// data_indication<payload_size>/read content          29.6 ns       15.8 ns        30.2 ns
// set_active_destination/parse                        13.3 ns       14.0 ns        14.4 ns
// set_active_destination/read                         75.0 ns       69.0 ns        66.7 ns
// set_active_destination/read content                 71.1 ns       48.2 ns        63.5 ns
// set_active_destination/verify                      408.8 ns      375.9 ns       519.3 ns
// set_active_destination/write                       430.1 ns      419.8 ns       542.1 ns
// set_active_destination/respond                     342.4 ns      326.7 ns       445.4 ns
// tcp_allocate/parse                                  12.6 ns       12.0 ns        14.7 ns
// tcp_data/parse                                       2.0 ns        2.6 ns         3.0 ns
// mturn_data<3>/parse                                  2.4 ns        3.3 ns         2.7 ns
// mturn_data<payload_size>/parse                       2.2 ns        3.1 ns         2.7 ns

#include <turner/bench.hpp>
#include <turner/attribute.hpp>
#include <turner/integrity.hpp>
#include <turner/msturn.hpp>
#include <turner/test.hpp>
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
using turner::msturn;
using turner_bench::owned;
using turner_bench::payload_size;
using turner_bench::sha1;
using turner_bench::sha256;
using turner_test::msturn_id;
using turner_test::peer_address;
using turner_test::server_address;

using message_result = pal::result<std::span<const std::byte>>;

constexpr msturn::credentials credentials{.username = "user", .realm = "realm", .nonce = "nonce"};

template <turner::integrity_algorithm Algorithm>
msturn::integrity_key &key ()
{
	static auto integrity = turner_bench::key<msturn, Algorithm>();
	return integrity;
}

struct allocate
{
	static constexpr size_t buffer_size = 256;
	static constexpr auto attributes = turner::attributes<
		msturn::ms_version,
		msturn::ms_service_quality,
		msturn::lifetime,
		msturn::bandwidth,
		msturn::requested_address_family,
		msturn::ms_sequence_number,
		msturn::multiplexed_session_id,
		msturn::username,
		msturn::realm,
		msturn::nonce
	>;
	using contents = turner_bench::contents<msturn::allocate::request, msturn::credentials>;

	[[nodiscard]] static message_result write (std::span<std::byte> buffer) noexcept
	{
		return turner::message_writer<msturn>{
			buffer,
			msturn_id,
			msturn::allocate::request{
				.ms_version = msturn::protocol_version::v4,
				.ms_service_quality = msturn::service_quality{
					.stream = msturn::stream_type::audio,
					.quality = msturn::delivery::best_effort,
				},
			}
		}
			.write(msturn::credentials{.username = "alice"})
			.finish();
	}

	[[nodiscard]] static message_result respond (turner::message_reader<msturn> request) noexcept
	{
		constexpr msturn::allocate::failure unauthorized{.error_code = turner::protocol_errc::unauthorized};
		return std::move(request).to_response(unauthorized)
			.write(msturn::challenge{.realm = "realm", .nonce = "nonce"})
			.write(msturn::error_details{.ms_version = msturn::protocol_version::v4})
			.finish();
	}
};

template <turner::integrity_algorithm Algorithm>
struct authenticated_allocate
{
	static constexpr size_t buffer_size = 256;
	static constexpr auto attributes = allocate::attributes;
	using contents = allocate::contents;

	static msturn::integrity_key &key ()
	{
		return ::key<Algorithm>();
	}

	[[nodiscard]] static message_result write (std::span<std::byte> buffer)
	{
		return turner::message_writer<msturn>{
			buffer,
			msturn_id,
			msturn::allocate::request{.ms_version = msturn::protocol_version::v4}
		}
			.write(credentials)
			.finish(key());
	}

	[[nodiscard]] static message_result respond (turner::message_reader<msturn> request)
	{
		return std::move(request).to_response(msturn::allocate::success{
			.lifetime = 600s,
			.xor_mapped_address = peer_address,
			.mapped_address = server_address,
		}).finish(key());
	}
};

struct allocate_success
{
	static constexpr size_t buffer_size = 256;
	static constexpr auto attributes = turner::attributes<
		msturn::lifetime,
		msturn::xor_mapped_address,
		msturn::mapped_address,
		msturn::ms_alternate_mapped_address,
		msturn::bandwidth,
		msturn::ms_version,
		msturn::ms_sequence_number,
		msturn::multiplexed_session_id
	>;
	using contents = turner_bench::contents<msturn::allocate::success>;

	static msturn::integrity_key &key ()
	{
		return ::key<sha1>();
	}

	[[nodiscard]] static message_result write (std::span<std::byte> buffer)
	{
		return turner::message_writer<msturn>{
			buffer,
			msturn_id,
			msturn::allocate::success{
				.lifetime = 600s,
				.xor_mapped_address = peer_address,
				.mapped_address = server_address,
				.ms_version = msturn::protocol_version::v4,
				.ms_sequence_number = msturn::sequence_number{.connection_id = {}, .sequence = 0},
			}
		}.finish(key());
	}
};

template <size_t Size, turner::integrity_algorithm Algorithm>
struct send_request
{
	static constexpr size_t buffer_size = 256 + Size;
	static constexpr auto attributes = turner::attributes<
		msturn::destination_address,
		msturn::data,
		msturn::ms_version,
		msturn::ms_sequence_number,
		msturn::multiplexed_session_id,
		msturn::username,
		msturn::realm,
		msturn::nonce
	>;
	using contents = turner_bench::contents<msturn::send_request::request, msturn::credentials>;

	static msturn::integrity_key &key ()
	{
		return ::key<Algorithm>();
	}

	[[nodiscard]] static message_result write (std::span<std::byte> buffer)
	{
		static const std::vector<std::byte> payload(Size);
		return turner::message_writer<msturn>{
			buffer,
			msturn_id,
			msturn::send_request::request{
				.destination_address = peer_address,
				.data = payload,
				.ms_version = msturn::protocol_version::v4,
				.ms_sequence_number = msturn::sequence_number{.connection_id = {}, .sequence = 1},
			}
		}
			.write(credentials)
			.finish(key());
	}
};

template <size_t Size>
struct data_indication
{
	static constexpr auto attributes = turner::attributes<msturn::remote_address, msturn::data>;
	using contents = turner_bench::contents<msturn::data_indication::indication>;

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
	static constexpr size_t buffer_size = 256;
	static constexpr auto attributes = turner::attributes<
		msturn::destination_address,
		msturn::ms_version,
		msturn::ms_sequence_number,
		msturn::multiplexed_session_id,
		msturn::username,
		msturn::realm,
		msturn::nonce
	>;
	using contents = turner_bench::contents<msturn::set_active_destination::request, msturn::credentials>;

	static msturn::integrity_key &key ()
	{
		return ::key<sha1>();
	}

	[[nodiscard]] static message_result write (std::span<std::byte> buffer)
	{
		return turner::message_writer<msturn>{
			buffer,
			msturn_id,
			msturn::set_active_destination::request{
				.destination_address = peer_address,
				.ms_version = msturn::protocol_version::v4,
				.ms_sequence_number = msturn::sequence_number{.connection_id = {}, .sequence = 1},
			}
		}
			.write(credentials)
			.finish(key());
	}

	[[nodiscard]] static message_result respond (turner::message_reader<msturn> request)
	{
		return std::move(request).to_response(msturn::set_active_destination::success{}).finish(key());
	}
};

TEMPLATE_TEST_CASE("msturn", "[!benchmark]",
	allocate,
	authenticated_allocate<sha1>,
	authenticated_allocate<sha256>,
	allocate_success,
	(send_request<3, sha1>),
	(send_request<payload_size, sha1>),
	(send_request<payload_size, sha256>),
	data_indication<3>,
	data_indication<payload_size>,
	set_active_destination)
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
		return msturn::parse(message, message.size());
	};

	BENCHMARK("read")
	{
		return turner_bench::parse<msturn>(message).read(TestType::attributes);
	};

	BENCHMARK("read content")
	{
		return TestType::contents::read(turner_bench::parse<msturn>(message));
	};

	if constexpr (requires { TestType::key(); })
	{
		auto &key = TestType::key();
		const auto parsed = turner_bench::parse<msturn>(message);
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
			return TestType::respond(msturn::parse(working, message.size()).value());
		};
		REQUIRE(respond());

		BENCHMARK("respond")
		{
			return respond();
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
