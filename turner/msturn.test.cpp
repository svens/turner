#include <turner/test.hpp>
#include <turner/msturn.hpp>
#include <turner/error.hpp>
#include <turner/session.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <turner/value.hpp>
#include <pal/net/ip/address_v6.hpp>
#include <pal/net/ip/port_type.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using turner::session_content;
using turner::msturn;
using turner_test::as_bytes;
using turner_test::buffer_of;
using turner_test::check_only_frame_written;
using turner_test::failed;
using turner_test::filler;
using turner_test::hex;
using turner_test::make_buffer;
using turner_test::msturn_id;
using turner_test::parse;
using turner_test::parse_as;
using turner_test::peer_address;
using turner_test::place_payload;
using turner_test::server_address;

static_assert(sizeof(msturn::transaction_id) == 16);
static_assert(msturn::transaction_id_offset == 4);
static_assert(msturn::header_size == 20);
static_assert(msturn::cookie_offset == 20);
static_assert(
	msturn::cookie == std::array
	{
		std::byte{0x00}, std::byte{0x0f}, std::byte{0x00}, std::byte{0x04},
		std::byte{0x72}, std::byte{0xc6}, std::byte{0x4b}, std::byte{0xc6},
	}
);
static_assert(msturn::header_size == msturn::transaction_id_offset + sizeof(msturn::transaction_id));
static_assert(msturn::attribute_alignment == 1);

static_assert(msturn::pseudo_tls_client_hello_size == 50);
static_assert(msturn::pseudo_tls_server_hello.size() == 5 + 0x4e);
static_assert(noexcept(msturn::parse_pseudo_tls({})));
static_assert(msturn::frame_header_size == 4);
static_assert(msturn::mturn_header_size == 12);
static_assert(msturn::max_headroom == 60);
static_assert(msturn::max_tailroom == 0);
static_assert(msturn::max_payload == 65479);
static_assert(
	std::same_as<msturn::mturn_session_id, decltype(msturn::multiplexed_session_id)::value_type::native_type>
);
static_assert(!std::is_default_constructible_v<msturn::frame>);
static_assert(!std::is_default_constructible_v<msturn::mturn_data>);
static_assert(noexcept(msturn::peek({})));
static_assert(noexcept(msturn::parse_frame({}, 0)));
static_assert(noexcept(msturn::parse_mturn_data({}, 0)));
static_assert(noexcept(msturn::make_frame({}, msturn::frame_kind::data, {})));
static_assert(noexcept(msturn::make_data_indication({}, msturn_id, peer_address, {})));

template <typename Protocol, typename Content>
concept readable = requires(const turner::message_reader<Protocol> &message)
{
	message.template read<Content>();
};

template <typename Protocol, typename Content>
concept startable = turner::message_content<Content>
	&& readable<Protocol, Content>
	&& std::constructible_from<
		turner::message_writer<Protocol>,
		std::span<std::byte>,
		const typename Protocol::transaction_id &,
		const Content &
	>;

template <typename Protocol, typename Content>
concept appendable = turner::message_content<Content>
	&& readable<Protocol, Content>
	&& requires(turner::message_writer<Protocol> &writer, const Content &content)
	{
		writer.write(content);
	};

static_assert(startable<msturn, msturn::allocate::request>);
static_assert(startable<msturn, msturn::allocate::success>);
static_assert(startable<msturn, msturn::allocate::failure>);
static_assert(startable<msturn, msturn::send_request::request>);
static_assert(startable<msturn, msturn::data_indication::indication>);
static_assert(startable<msturn, msturn::set_active_destination::request>);
static_assert(startable<msturn, msturn::set_active_destination::success>);
static_assert(startable<msturn, msturn::set_active_destination::failure>);
static_assert(!startable<turner::stun, msturn::allocate::request>);
static_assert(!startable<turner::turn, msturn::allocate::request>);
static_assert(!startable<turner::turn, msturn::data_indication::indication>);

static_assert(appendable<msturn, msturn::credentials>);
static_assert(appendable<msturn, msturn::challenge>);
static_assert(appendable<msturn, msturn::error>);
static_assert(appendable<msturn, msturn::error_details>);
static_assert(appendable<msturn, msturn::diagnostics>);
static_assert(!appendable<turner::stun, msturn::credentials>);
static_assert(!appendable<turner::turn, msturn::error_details>);
static_assert(!appendable<msturn, turner::stun::error>);
static_assert(!appendable<msturn, turner::stun::credentials>);

static_assert(msturn::allocate::request::type == 0x0003);
static_assert(msturn::allocate::success::type == 0x0103);
static_assert(msturn::allocate::failure::type == 0x0113);
static_assert(msturn::send_request::request::type == 0x0004);
static_assert(msturn::data_indication::indication::type == 0x0115);
static_assert(msturn::set_active_destination::request::type == 0x0006);
static_assert(msturn::set_active_destination::success::type == 0x0106);
static_assert(msturn::set_active_destination::failure::type == 0x0116);

template <typename Method>
concept has_success = requires { typename Method::success; };

template <typename Method>
concept has_failure = requires { typename Method::failure; };

template <typename Method>
concept has_request = requires { typename Method::request; };

static_assert(!has_success<msturn::send_request>);
static_assert(!has_failure<msturn::send_request>);
static_assert(!has_request<msturn::data_indication>);
static_assert(!has_success<msturn::data_indication>);
static_assert(!has_failure<msturn::data_indication>);

template <typename... Content>
concept can_list_unknown = requires(const turner::message_reader<msturn> &message)
{
	message.template unknown<Content...>();
};

static_assert(can_list_unknown<msturn::allocate::request, msturn::credentials, msturn::diagnostics>);
static_assert(
	can_list_unknown<msturn::allocate::failure, msturn::challenge, msturn::error_details, msturn::diagnostics>
);
static_assert(!can_list_unknown<msturn::credentials, msturn::challenge>);

constexpr turner::transport_address ipv6_peer_address
{
	pal::net::ip::address_v6{
		pal::net::ip::address_v6::bytes_type{0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}
	},
	pal::net::ip::port_type{32853},
};

constexpr std::string_view id_hex = "2112a442" "0102030405060708090a0b0c";
constexpr std::string_view cookie_hex = "000f0004" "72c64bc6";
constexpr std::string_view ipv4_peer_hex = "00120008" "00018055" "c0000201";
constexpr std::string_view ipv6_peer_hex =
	"00120014" "00028055" "20010db8" "00000000" "00000000" "00000001";

constexpr auto session_id = turner_test::bytes("1112131415161718");

static_assert(noexcept(msturn::make_mturn_data({}, session_id, {})));

constexpr size_t payload_offset = 72;

struct payload_case
{
	std::string_view payload;
	std::string_view payload_hex;
	std::string_view ipv4_length_hex;
	std::string_view ipv6_length_hex;
	std::string_view data_hex;
	std::string_view frame_length_hex;
	std::string_view mturn_length_hex;
};

constexpr payload_case payload_cases[] =
{
	{"", "", "0018", "0024", "00130000", "0000", "0008"},
	{"a", "61", "0019", "0025", "00130001" "61", "0001", "0009"},
	{"ab", "6162", "001a", "0026", "00130002" "6162", "0002", "000a"},
	{"abc", "616263", "001b", "0027", "00130003" "616263", "0003", "000b"},
	{"abcd", "61626364", "001c", "0028", "00130004" "61626364", "0004", "000c"},
};

constexpr auto pseudo_tls_client_hello = turner_test::bytes(
	"16" "0301" "002d" "01" "000029" "0301"
	"11121314" "21222324252627283132333435363738414243444546474851525354"
	"00" "0002" "0018" "01" "00"
);

TEST_CASE("msturn")
{
	SECTION("parse_pseudo_tls")
	{
		const std::span<const std::byte> hello{pseudo_tls_client_hello};

		SECTION("whole")
		{
			CHECK(msturn::parse_pseudo_tls(hello).has_value());
		}

		SECTION("following bytes")
		{
			auto bytes = buffer_of(hello, 4);
			CHECK(msturn::parse_pseudo_tls(bytes).has_value());
		}

		SECTION("prefix")
		{
			const auto size = GENERATE(range(size_t{0}, msturn::pseudo_tls_client_hello_size));
			CAPTURE(size);
			CHECK(msturn::parse_pseudo_tls(hello.first(size)) == failed(turner::errc::incomplete));
		}

		SECTION("fixed field changed")
		{
			const auto offset = GENERATE(
				range(size_t{0}, size_t{11}),
				range(size_t{43}, msturn::pseudo_tls_client_hello_size)
			);
			CAPTURE(offset);
			auto bytes = buffer_of(hello);
			bytes[offset] ^= std::byte{0x01};
			CHECK(msturn::parse_pseudo_tls(std::span{bytes}.first(offset + 1))
				==
				failed(turner::errc::unexpected_message_type)
			);
			CHECK(msturn::parse_pseudo_tls(bytes) == failed(turner::errc::unexpected_message_type));
		}

		SECTION("time and random value changed")
		{
			const auto offset = GENERATE(range(size_t{11}, size_t{43}));
			CAPTURE(offset);
			auto bytes = buffer_of(hello);
			bytes[offset] ^= std::byte{0x01};
			CHECK(msturn::parse_pseudo_tls(bytes).has_value());
		}

		SECTION("real TLS ClientHello")
		{
			static constexpr auto tls = turner_test::bytes("16030100" "c8010000" "c40303");
			CHECK(msturn::parse_pseudo_tls(tls) == failed(turner::errc::unexpected_message_type));
		}
	}

	SECTION("pseudo_tls_server_hello")
	{
		const std::span<const std::byte> hello{msturn::pseudo_tls_server_hello};
		CHECK(hex(hello.first(11)) == "16" "0301" "004e" "02" "000046" "0301");
		CHECK(hex(hello.subspan(43, 1)) == "20");
		CHECK(hex(hello.subspan(76)) == "0018" "00" "0e" "000000");
	}

	SECTION("peek")
	{
		static constexpr auto minimal_message = turner_test::bytes(
			"00060008" "2112a442" "01020304" "05060708" "090a0b0c"
			"000f0004" "72c64bc6"
		);
		static constexpr auto mturn_packet = turner_test::bytes("ff10000b" "1112131415161718" "616263");

		SECTION("message")
		{
			CHECK(msturn::peek(minimal_message) == session_content::message);
			CHECK(msturn::peek(turner_test::msturn_message::allocate_request) == session_content::message);
			CHECK(msturn::peek(turner_test::msturn_message::data_indication) == session_content::message);
		}

		SECTION("too short for message")
		{
			CHECK(msturn::peek(std::span{minimal_message}.first(27)) == session_content::other);
		}

		SECTION("wrong cookie")
		{
			const auto offset = GENERATE(range(size_t{20}, size_t{28}));
			CAPTURE(offset);
			auto bytes = buffer_of(minimal_message);
			bytes[offset] ^= std::byte{0x01};
			CHECK(msturn::peek(bytes) == session_content::other);
		}

		SECTION("message type high bits")
		{
			const auto first = GENERATE(std::byte{0x40}, std::byte{0x80}, std::byte{0xc0});
			auto bytes = buffer_of(minimal_message);
			bytes[0] = first;
			CHECK(msturn::peek(bytes) == session_content::other);
		}

		SECTION("raw data")
		{
			static constexpr auto dtls = turner_test::bytes(
				"16fefd00" "00000000" "00000000" "00000000" "00000000" "00000000" "00000000" "00000000"
			);
			CHECK(msturn::peek({}) == session_content::other);
			CHECK(msturn::peek(turner_test::rfc5769::request) == session_content::other);
			CHECK(msturn::peek(dtls) == session_content::other);
		}

		SECTION("mturn packet")
		{
			CHECK(msturn::peek(mturn_packet) == session_content::data);
			CHECK(msturn::peek(turner_test::bytes("ff100008" "1112131415161718")) == session_content::data);
		}

		SECTION("not mturn packet")
		{
			CHECK(msturn::peek(turner_test::bytes("ff")) == session_content::other);
			CHECK(msturn::peek(std::span{mturn_packet}.first(11)) == session_content::other);
			CHECK(msturn::peek(std::span{mturn_packet}.first(14)) == session_content::other);
			static constexpr auto wrong_channel = turner_test::bytes(
				"ff11000b" "1112131415161718" "616263"
			);
			static constexpr auto wrong_length = turner_test::bytes(
				"ff10000a" "1112131415161718" "616263"
			);
			CHECK(msturn::peek(wrong_channel) == session_content::other);
			CHECK(msturn::peek(wrong_length) == session_content::other);
		}
	}

	SECTION("parse_frame")
	{
		SECTION("control")
		{
			static constexpr auto bytes = turner_test::bytes("02000003" "616263");
			const auto frame = msturn::parse_frame(bytes, bytes.size());
			REQUIRE(frame);
			CHECK(frame->kind() == msturn::frame_kind::control);
			CHECK(frame->size() == bytes.size());
			CHECK(frame->payload().data() == bytes.data() + 4);
			CHECK(frame->payload().size() == 3);
		}

		SECTION("data")
		{
			static constexpr auto bytes = turner_test::bytes("03000001" "61");
			const auto frame = msturn::parse_frame(bytes, bytes.size());
			REQUIRE(frame);
			CHECK(frame->kind() == msturn::frame_kind::data);
			CHECK(frame->payload().data() == bytes.data() + 4);
			CHECK(frame->payload().size() == 1);
		}

		SECTION("empty payload")
		{
			static constexpr auto bytes = turner_test::bytes("03000000");
			const auto frame = msturn::parse_frame(bytes, bytes.size());
			REQUIRE(frame);
			CHECK(frame->size() == 4);
			CHECK(frame->payload().empty());
		}

		SECTION("reserved byte is ignored")
		{
			static constexpr auto bytes = turner_test::bytes("02ff0000");
			CHECK(msturn::parse_frame(bytes, bytes.size()).has_value());
		}

		SECTION("following bytes")
		{
			static constexpr auto bytes = turner_test::bytes("03000001" "61" "ffff");
			const auto frame = msturn::parse_frame(bytes, bytes.size());
			REQUIRE(frame);
			CHECK(frame->size() == 5);
		}

		SECTION("unknown type")
		{
			const auto type = GENERATE(std::byte{0}, std::byte{1}, std::byte{4}, std::byte{0xff});
			auto bytes = buffer_of(turner_test::bytes("02000000"));
			bytes[0] = type;
			CHECK(msturn::parse_frame(bytes, bytes.size())
				==
				failed(turner::errc::unexpected_message_type)
			);
		}

		SECTION("unknown type is reported before length")
		{
			static constexpr auto bytes = turner_test::bytes("0400ffff");
			CHECK(msturn::parse_frame(bytes, bytes.size())
				==
				failed(turner::errc::unexpected_message_type)
			);
		}

		SECTION("truncated header")
		{
			static constexpr auto bytes = turner_test::bytes("02000000");
			const auto received = GENERATE(range(size_t{0}, size_t{4}));
			CAPTURE(received);
			CHECK(msturn::parse_frame(bytes, received) == failed(turner::errc::incomplete));
		}

		SECTION("truncated payload")
		{
			static constexpr auto bytes = turner_test::bytes("02000003" "616263");
			CHECK(msturn::parse_frame(bytes, bytes.size() - 1) == failed(turner::errc::incomplete));
		}

		SECTION("stream of frames")
		{
			static constexpr auto stream = turner_test::bytes(
				"02000003" "616263"
				"03000000"
				"03000002" "6465"
			);
			const auto received = GENERATE(range(size_t{0}, stream.size() + 1));
			CAPTURE(received);

			size_t consumed = 0;
			size_t frames = 0;
			while (true)
			{
				const auto frame = msturn::parse_frame(
					std::span{stream}.subspan(consumed),
					received - consumed
				);
				if (!frame)
				{
					CHECK(frame.error() == turner::errc::incomplete);
					break;
				}
				consumed += frame->size();
				++frames;
			}
			CHECK(frames == size_t{received >= 7} + size_t{received >= 11} + size_t{received >= 17});
		}
	}

	SECTION("make_frame")
	{
		const auto &c = GENERATE(from_range(payload_cases));
		const auto kind = GENERATE(msturn::frame_kind::control, msturn::frame_kind::data);
		CAPTURE(c.payload);

		auto buffer = make_buffer(128);
		const auto payload = place_payload(buffer, payload_offset, c.payload);
		const auto frame = msturn::make_frame(buffer, kind, payload);

		std::string expected{kind == msturn::frame_kind::control ? "0200" : "0300"};
		expected.append(c.frame_length_hex).append(c.payload_hex);
		CHECK(hex(frame) == expected);
		CHECK(frame.data() == buffer.data() + payload_offset - 4);
		check_only_frame_written(buffer, frame);

		const auto parsed = msturn::parse_frame(frame, frame.size());
		REQUIRE(parsed);
		CHECK(parsed->kind() == kind);
		CHECK(hex(parsed->payload()) == c.payload_hex);
	}

	SECTION("parse_mturn_data")
	{
		SECTION("valid")
		{
			static constexpr auto bytes = turner_test::bytes("ff10000b" "1112131415161718" "616263");
			const auto packet = msturn::parse_mturn_data(bytes, bytes.size());
			REQUIRE(packet);
			CHECK(hex(packet->session_id()) == "1112131415161718");
			CHECK(packet->session_id().data() == bytes.data() + 4);
			CHECK(hex(packet->payload()) == "616263");
			CHECK(packet->payload().data() == bytes.data() + 12);
			CHECK(packet->size() == bytes.size());
		}

		SECTION("empty payload")
		{
			static constexpr auto bytes = turner_test::bytes("ff100008" "1112131415161718");
			const auto packet = msturn::parse_mturn_data(bytes, bytes.size());
			REQUIRE(packet);
			CHECK(packet->payload().empty());
			CHECK(packet->size() == 12);
		}

		SECTION("following bytes")
		{
			static constexpr auto bytes = turner_test::bytes("ff100009" "1112131415161718" "61" "ffff");
			const auto packet = msturn::parse_mturn_data(bytes, bytes.size());
			REQUIRE(packet);
			CHECK(packet->size() == 13);
		}

		SECTION("length below session id")
		{
			static constexpr auto bytes = turner_test::bytes("ff100007" "1112131415161718");
			CHECK(msturn::parse_mturn_data(bytes, bytes.size())
				==
				failed(turner::errc::unexpected_message_length)
			);
		}

		SECTION("wrong channel")
		{
			static constexpr auto bytes = turner_test::bytes("ff110008" "1112131415161718");
			CHECK(msturn::parse_mturn_data(bytes, bytes.size())
				==
				failed(turner::errc::unexpected_message_type)
			);
		}

		SECTION("wrong channel is reported before length")
		{
			static constexpr auto bytes = turner_test::bytes("ff11000b" "1112131415161718");
			CHECK(msturn::parse_mturn_data(bytes, bytes.size())
				==
				failed(turner::errc::unexpected_message_type)
			);
		}

		SECTION("shorter than header")
		{
			static constexpr auto bytes = turner_test::bytes("ff100007" "11121314151617");
			CHECK(msturn::parse_mturn_data(bytes, bytes.size()) == failed(turner::errc::incomplete));
		}

		SECTION("truncated")
		{
			static constexpr auto bytes = turner_test::bytes("ff10000b" "1112131415161718" "616263");
			const auto received = GENERATE(size_t{0}, size_t{11}, size_t{12}, size_t{14});
			CAPTURE(received);
			CHECK(msturn::parse_mturn_data(bytes, received) == failed(turner::errc::incomplete));
		}
	}

	SECTION("make_mturn_data")
	{
		SECTION("payload sizes")
		{
			const auto &c = GENERATE(from_range(payload_cases));
			CAPTURE(c.payload);

			auto buffer = make_buffer(128);
			const auto payload = place_payload(buffer, payload_offset, c.payload);
			const auto packet = msturn::make_mturn_data(buffer, session_id, payload);

			std::string expected{"ff10"};
			expected.append(c.mturn_length_hex).append("1112131415161718").append(c.payload_hex);
			CHECK(hex(packet) == expected);
			CHECK(packet.data() == buffer.data() + payload_offset - 12);
			check_only_frame_written(buffer, packet);

			const auto parsed = msturn::parse_mturn_data(packet, packet.size());
			REQUIRE(parsed);
			CHECK(hex(parsed->session_id()) == "1112131415161718");
			CHECK(hex(parsed->payload()) == c.payload_hex);
		}

		SECTION("session id in bytes being written")
		{
			const auto id_distance = GENERATE(size_t{12}, size_t{14});
			CAPTURE(id_distance);

			auto buffer = make_buffer(128);
			const auto payload = place_payload(buffer, payload_offset, "abc");
			const auto id_bytes = std::span{buffer}.subspan(payload_offset - id_distance).first<8>();
			std::ranges::copy(session_id, id_bytes.begin());

			const msturn::mturn_session_id id{id_bytes};
			CHECK(hex(msturn::make_mturn_data(buffer, id, payload))
				==
				"ff10000b" "1112131415161718" "616263"
			);
		}
	}

	SECTION("make_data_indication")
	{
		const auto &c = GENERATE(from_range(payload_cases));
		const bool ipv6 = GENERATE(false, true);
		CAPTURE(c.payload, ipv6);

		const auto &peer = ipv6 ? ipv6_peer_address : peer_address;
		const size_t prefix = ipv6 ? 56 : 44;

		auto buffer = make_buffer(128);
		const auto payload = place_payload(buffer, payload_offset, c.payload);
		const auto message = msturn::make_data_indication(buffer, msturn_id, peer, payload);

		std::string expected{"0115"};
		expected.append(ipv6 ? c.ipv6_length_hex : c.ipv4_length_hex)
			.append(id_hex)
			.append(cookie_hex)
			.append(ipv6 ? ipv6_peer_hex : ipv4_peer_hex)
			.append(c.data_hex);
		CHECK(hex(message) == expected);
		CHECK(message.data() == buffer.data() + payload_offset - prefix);
		check_only_frame_written(buffer, message);

		std::vector<std::byte> copy;
		const auto indication = parse_as<msturn>(message, copy);
		CHECK(indication.transaction_id() == msturn_id);
		CHECK(indication.read(msturn::remote_address) == peer);
		const auto data = indication.read(msturn::data);
		REQUIRE(data);
		CHECK(hex(*data) == c.payload_hex);
	}

	SECTION("make_data_indication: existing vector")
	{
		auto buffer = make_buffer(128);
		const auto payload = place_payload(buffer, payload_offset, "abc");
		CHECK(hex(msturn::make_data_indication(buffer, msturn_id, server_address, payload))
			==
			hex(turner_test::msturn_message::data_indication)
		);
	}

	SECTION("max_payload")
	{
		std::vector<std::byte> buffer(msturn::max_headroom + msturn::max_payload, filler);
		const auto payload = std::span<const std::byte>{buffer}.subspan(msturn::max_headroom);

		const auto message = msturn::make_data_indication(buffer, msturn_id, ipv6_peer_address, payload);
		CHECK(hex(message.first(4)) == "0115ffeb");

		const auto frame = msturn::make_frame(buffer, msturn::frame_kind::control, message);
		CHECK(frame.size() == buffer.size());
		CHECK(hex(frame.first(4)) == "0200ffff");

		const auto parsed = msturn::parse_frame(frame, frame.size());
		REQUIRE(parsed);
		std::vector<std::byte> copy;
		const auto indication = parse_as<msturn>(parsed->payload(), copy);
		const auto data = indication.read(msturn::data);
		REQUIRE(data);
		CHECK(data->size() == msturn::max_payload);
	}

	SECTION("allocate: read request")
	{
		auto buffer = buffer_of(turner_test::msturn_message::allocate_request);
		const auto message = parse<msturn>(buffer);
		const auto request = message.read<msturn::allocate::request>();
		REQUIRE(request);
		REQUIRE(request->ms_version);
		CHECK(*request->ms_version == msturn::protocol_version::v4);
		REQUIRE(request->ms_service_quality);
		CHECK(*request->ms_service_quality == msturn::service_quality{
			.stream = msturn::stream_type::audio,
			.quality = msturn::delivery::best_effort,
		});
		CHECK_FALSE(request->lifetime);
		CHECK_FALSE(request->ms_sequence_number);

		const auto credentials = message.read<msturn::credentials>();
		REQUIRE(credentials);
		REQUIRE(credentials->username);
		CHECK(*credentials->username == "alice");
		CHECK_FALSE(credentials->realm);
		CHECK_FALSE(credentials->nonce);
	}

	SECTION("allocate: request round trip")
	{
		auto buffer = make_buffer();
		const auto message = turner::message_writer<msturn>{
			buffer,
			msturn_id,
			msturn::allocate::request{
				.ms_version = msturn::protocol_version::v6,
				.ms_service_quality = msturn::service_quality{
					.stream = msturn::stream_type::video,
					.quality = msturn::delivery::reliable,
				},
				.lifetime = 0s,
				.bandwidth = uint32_t{256},
				.requested_address_family = turner::address_family::v6,
				.ms_sequence_number = msturn::sequence_number{.connection_id = {}, .sequence = 7},
				.multiplexed_session_id = session_id,
			}
		}.finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		const auto request = parse_as<msturn>(*message, copy).read<msturn::allocate::request>();
		REQUIRE(request);
		REQUIRE(request->ms_version);
		CHECK(*request->ms_version == msturn::protocol_version::v6);
		REQUIRE(request->ms_service_quality);
		CHECK(request->ms_service_quality->stream == msturn::stream_type::video);
		CHECK(request->ms_service_quality->quality == msturn::delivery::reliable);
		REQUIRE(request->lifetime);
		CHECK(*request->lifetime == 0s);
		REQUIRE(request->bandwidth);
		CHECK(*request->bandwidth == 256);
		REQUIRE(request->requested_address_family);
		CHECK(*request->requested_address_family == turner::address_family::v6);
		REQUIRE(request->ms_sequence_number);
		CHECK(request->ms_sequence_number->sequence == 7);
		REQUIRE(request->multiplexed_session_id);
		CHECK(std::ranges::equal(*request->multiplexed_session_id, session_id));
	}

	SECTION("allocate: success round trip")
	{
		auto buffer = make_buffer();
		const auto message = turner::message_writer<msturn>{
			buffer,
			msturn_id,
			msturn::allocate::success{
				.lifetime = 600s,
				.xor_mapped_address = peer_address,
				.mapped_address = server_address,
				.ms_alternate_mapped_address = ipv6_peer_address,
				.bandwidth = uint32_t{256},
				.ms_version = msturn::protocol_version::v4,
				.ms_sequence_number = msturn::sequence_number{.connection_id = {}, .sequence = 0},
				.multiplexed_session_id = session_id,
			}
		}.finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		const auto success = parse_as<msturn>(*message, copy).read<msturn::allocate::success>();
		REQUIRE(success);
		CHECK(success->lifetime == 600s);
		CHECK(success->xor_mapped_address == peer_address);
		CHECK(success->mapped_address == server_address);
		CHECK(success->ms_alternate_mapped_address == ipv6_peer_address);
		REQUIRE(success->bandwidth);
		CHECK(*success->bandwidth == 256);
		REQUIRE(success->ms_version);
		CHECK(*success->ms_version == msturn::protocol_version::v4);
		REQUIRE(success->ms_sequence_number);
		CHECK(success->ms_sequence_number->sequence == 0);
		REQUIRE(success->multiplexed_session_id);
		CHECK(std::ranges::equal(*success->multiplexed_session_id, session_id));
	}

	SECTION("allocate: success without xor mapped address")
	{
		auto buffer = buffer_of(turner_test::msturn_message::allocate_success);
		CHECK(parse<msturn>(buffer).read<msturn::allocate::success>()
			==
			failed(turner::errc::attribute_not_found)
		);
	}

	SECTION("allocate: read challenge")
	{
		auto buffer = buffer_of(turner_test::msturn_message::allocate_error);
		const auto response = parse<msturn>(buffer);
		const auto failure = response.read<msturn::allocate::failure>();
		REQUIRE(failure);
		CHECK(failure->error_code == turner::protocol_errc::unauthorized);
		const auto challenge = response.read<msturn::challenge>();
		REQUIRE(challenge);
		CHECK(challenge->realm == "example.org");
		CHECK(challenge->nonce == "nonce");
		const auto details = response.read<msturn::error_details>();
		REQUIRE(details);
		REQUIRE(details->ms_version);
		CHECK(*details->ms_version == msturn::protocol_version::v4);
		CHECK_FALSE(details->alternate_server);
		CHECK(response.unknown<msturn::allocate::failure, msturn::challenge, msturn::error_details>()
			==
			turner::attribute_type_list{}
		);
	}

	SECTION("allocate: failure with details round trip")
	{
		auto buffer = make_buffer();
		const auto message = turner::message_writer<msturn>{
			buffer,
			msturn_id,
			msturn::allocate::failure{.error_code = turner::protocol_errc::try_alternate}
		}
			.write(msturn::error_details{
				.ms_version = msturn::protocol_version::v4,
				.unknown_attributes = turner::attribute_type_list{{0x0024, 0x0025}},
				.alternate_server = server_address,
				.ms_alternate_host_name = "relay.example.org",
			}).finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		const auto response = parse_as<msturn>(*message, copy);
		const auto failure = response.read<msturn::allocate::failure>();
		REQUIRE(failure);
		CHECK(failure->error_code == turner::protocol_errc::try_alternate);
		const auto details = response.read<msturn::error_details>();
		REQUIRE(details);
		REQUIRE(details->ms_version);
		CHECK(*details->ms_version == msturn::protocol_version::v4);
		CHECK(details->unknown_attributes == turner::attribute_type_list{{0x0024, 0x0025}});
		CHECK(details->alternate_server == server_address);
		CHECK(details->ms_alternate_host_name == std::string_view{"relay.example.org"});
	}

	SECTION("allocate: diagnostics round trip")
	{
		const auto tag = turner_test::bytes(
			"00000001" "0102030405060708090a0b0c0d0e0f10" "1112131415161718191a1b1c1d1e1f2021222324"
		);
		auto buffer = make_buffer();
		const auto message = turner::message_writer<msturn>{buffer, msturn_id, msturn::allocate::request{}}
			.write(msturn::diagnostics{.app_id = uint32_t{1}, .secure_tag = tag})
			.finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		const auto diagnostics = parse_as<msturn>(*message, copy).read<msturn::diagnostics>();
		REQUIRE(diagnostics);
		REQUIRE(diagnostics->app_id);
		CHECK(*diagnostics->app_id == 1);
		REQUIRE(diagnostics->secure_tag);
		CHECK(std::ranges::equal(*diagnostics->secure_tag, tag));
	}

	SECTION("send_request: read")
	{
		auto buffer = buffer_of(turner_test::msturn_message::send_request);
		const auto message = parse<msturn>(buffer);
		const auto request = message.read<msturn::send_request::request>();
		REQUIRE(request);
		CHECK(request->destination_address == server_address);
		REQUIRE(request->data);
		CHECK(std::ranges::equal(*request->data, as_bytes("abc")));
		REQUIRE(request->ms_version);
		CHECK(*request->ms_version == msturn::protocol_version::v4);

		const auto credentials = message.read<msturn::credentials>();
		REQUIRE(credentials);
		REQUIRE(credentials->username);
		CHECK(*credentials->username == "alice");

		CHECK(message.unknown<msturn::send_request::request>() == turner::attribute_type_list{{0x0006}});
		CHECK(message.unknown<msturn::send_request::request, msturn::credentials>()
			==
			turner::attribute_type_list{}
		);
	}

	SECTION("send_request: without data")
	{
		auto buffer = make_buffer();
		const auto message = turner::message_writer<msturn>{
			buffer,
			msturn_id,
			msturn::send_request::request{.destination_address = peer_address}
		}.finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		const auto request = parse_as<msturn>(*message, copy).read<msturn::send_request::request>();
		REQUIRE(request);
		CHECK(request->destination_address == peer_address);
		CHECK_FALSE(request->data);
	}

	SECTION("send_request: without destination address")
	{
		auto buffer = make_buffer();
		const auto message = turner::message_writer<msturn>{
			buffer,
			msturn_id,
			msturn::send_request::request::type
		}
			.write(msturn::data, as_bytes("abc"))
			.finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		CHECK(parse_as<msturn>(*message, copy).read<msturn::send_request::request>()
			==
			failed(turner::errc::attribute_not_found)
		);
	}

	SECTION("data_indication")
	{
		auto buffer = buffer_of(turner_test::msturn_message::data_indication);
		const auto indication = parse<msturn>(buffer).read<msturn::data_indication::indication>();
		REQUIRE(indication);
		CHECK(indication->remote_address == server_address);
		CHECK(std::ranges::equal(*indication->data, as_bytes("abc")));

		auto written = make_buffer();
		CHECK(hex(turner::message_writer<msturn>{
			written,
			msturn_id,
			msturn::data_indication::indication{.remote_address = server_address, .data = as_bytes("abc")}
		}.finish()) == hex(turner_test::msturn_message::data_indication));
	}

	SECTION("data_indication: without data")
	{
		auto buffer = make_buffer();
		const auto message = turner::message_writer<msturn>{
			buffer,
			msturn_id,
			msturn::data_indication::indication::type
		}
			.write(msturn::remote_address, peer_address)
			.finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		CHECK(parse_as<msturn>(*message, copy).read<msturn::data_indication::indication>()
			==
			failed(turner::errc::attribute_not_found)
		);
	}

	SECTION("set_active_destination")
	{
		auto request_buffer = buffer_of(turner_test::msturn_message::set_active_destination_request);
		const auto request = parse<msturn>(request_buffer).read<msturn::set_active_destination::request>();
		REQUIRE(request);
		CHECK(request->destination_address == server_address);
		CHECK_FALSE(request->ms_version);

		auto success_buffer = buffer_of(turner_test::msturn_message::set_active_destination_success);
		CHECK(parse<msturn>(success_buffer).read<msturn::set_active_destination::success>());

		auto error_buffer = buffer_of(turner_test::msturn_message::set_active_destination_error);
		const auto failure = parse<msturn>(error_buffer).read<msturn::set_active_destination::failure>();
		REQUIRE(failure);
		CHECK(failure->error_code == turner::protocol_errc::unauthorized);
		CHECK(parse<msturn>(error_buffer).read<msturn::challenge>()
			==
			failed(turner::errc::attribute_not_found)
		);

		auto written = make_buffer();
		CHECK(hex(turner::message_writer<msturn>{
			written,
			msturn_id,
			msturn::set_active_destination::request{.destination_address = server_address}
		}.finish()) == hex(turner_test::msturn_message::set_active_destination_request));
		CHECK(hex(turner::message_writer<msturn>{
			written,
			msturn_id,
			msturn::set_active_destination::success{}
		}.finish()) == hex(turner_test::msturn_message::set_active_destination_success));
		CHECK(hex(turner::message_writer<msturn>{
			written,
			msturn_id,
			msturn::set_active_destination::failure{.error_code = turner::protocol_errc::unauthorized}
		}.finish()) == hex(turner_test::msturn_message::set_active_destination_error));
	}

	SECTION("set_active_destination: without destination address")
	{
		auto buffer = buffer_of(turner_test::msturn_message::set_active_destination_request_0x8028);
		CHECK(parse<msturn>(buffer).read<msturn::set_active_destination::request>()
			==
			failed(turner::errc::attribute_not_found)
		);
	}
}

} // namespace
