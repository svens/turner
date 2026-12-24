#include <turner/test.hpp>
#include <turner/turn.hpp>
#include <turner/error.hpp>
#include <turner/session.hpp>
#include <turner/stun.hpp>
#include <turner/value.hpp>
#include <pal/net/ip/address_v6.hpp>
#include <pal/net/ip/port_type.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <algorithm>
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
using turner::stun;
using turner::transport;
using turner::turn;
using turner_test::as_bytes;
using turner_test::buffer_of;
using turner_test::check_only_frame_written;
using turner_test::failed;
using turner_test::filler;
using turner_test::hex;
using turner_test::make_buffer;
using turner_test::parse;
using turner_test::parse_as;
using turner_test::peer_address;
using turner_test::place_payload;
using turner_test::stun_id;

static_assert(turn::header_size == stun::header_size);

static_assert(turn::max_headroom == 48);
static_assert(turn::max_tailroom == 3);
static_assert(turn::max_payload == 65504);
static_assert(!std::is_default_constructible_v<turn::channel_data>);
static_assert(std::is_trivially_copyable_v<turn::channel_data>);
static_assert(noexcept(turn::peek({})));
static_assert(noexcept(turn::parse_channel_data({}, 0, transport::datagram)));
static_assert(noexcept(turn::make_channel_data({}, 0, {})));
static_assert(noexcept(turn::make_data_indication({}, stun_id, peer_address, {})));

template <typename Protocol, typename Content>
concept startable = turner::message_content<Content>
	&& requires(const turner::message_reader<Protocol> &message)
	{
		message.template read<Content>();
	}
	&& std::constructible_from<
		turner::message_writer<Protocol>,
		std::span<std::byte>,
		const typename Protocol::transaction_id &,
		const Content &
	>;

static_assert(startable<turn, turn::allocate::request>);
static_assert(startable<turn, turn::allocate::success>);
static_assert(startable<turn, turn::allocate::failure>);
static_assert(startable<turn, turn::refresh::request>);
static_assert(startable<turn, turn::refresh::success>);
static_assert(startable<turn, turn::refresh::failure>);
static_assert(startable<turn, turn::send_indication::indication>);
static_assert(startable<turn, turn::data_indication::indication>);
static_assert(startable<turn, turn::create_permission::request>);
static_assert(startable<turn, turn::create_permission::success>);
static_assert(startable<turn, turn::create_permission::failure>);
static_assert(startable<turn, turn::channel_bind::request>);
static_assert(startable<turn, turn::channel_bind::success>);
static_assert(startable<turn, turn::channel_bind::failure>);
static_assert(!startable<stun, turn::allocate::request>);
static_assert(!startable<stun, turn::data_indication::indication>);

static_assert(turn::allocate::request::type == 0x0003);
static_assert(turn::allocate::success::type == 0x0103);
static_assert(turn::allocate::failure::type == 0x0113);
static_assert(turn::refresh::request::type == 0x0004);
static_assert(turn::refresh::success::type == 0x0104);
static_assert(turn::refresh::failure::type == 0x0114);
static_assert(turn::send_indication::indication::type == 0x0016);
static_assert(turn::data_indication::indication::type == 0x0017);
static_assert(turn::create_permission::request::type == 0x0008);
static_assert(turn::create_permission::success::type == 0x0108);
static_assert(turn::create_permission::failure::type == 0x0118);
static_assert(turn::channel_bind::request::type == 0x0009);
static_assert(turn::channel_bind::success::type == 0x0109);
static_assert(turn::channel_bind::failure::type == 0x0119);

constexpr turner::transport_address ipv6_peer_address
{
	pal::net::ip::address_v6
	{
		pal::net::ip::address_v6::bytes_type{0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}
	},
	pal::net::ip::port_type{32853},
};

constexpr std::string_view id_hex = "2112a442" "0102030405060708090a0b0c";
constexpr std::string_view ipv4_peer_hex = "00120008" "0001a147" "e112a643";
constexpr std::string_view ipv6_peer_hex =
	"00120014" "0002a147" "0113a9fa" "01020304" "05060708" "090a0b0d";

constexpr size_t payload_offset = 64;

struct payload_case
{
	std::string_view payload;
	std::string_view channel_data_hex;
	std::string_view ipv4_length_hex;
	std::string_view ipv6_length_hex;
	std::string_view data_hex;
};

constexpr payload_case payload_cases[] =
{
	{"", "40010000", "0010", "001c", "00130000"},
	{"a", "40010001" "61000000", "0014", "0020", "00130001" "61000000"},
	{"ab", "40010002" "61620000", "0014", "0020", "00130002" "61620000"},
	{"abc", "40010003" "61626300", "0014", "0020", "00130003" "61626300"},
	{"abcd", "40010004" "61626364", "0014", "0020", "00130004" "61626364"},
};

TEST_CASE("turn")
{
	SECTION("peek")
	{
		const auto first_byte = [](unsigned value)
		{
			return std::vector<std::byte>{static_cast<std::byte>(value)};
		};

		CHECK(turn::peek({}) == session_content::need_more);
		CHECK(turn::peek(first_byte(0)) == session_content::message);
		CHECK(turn::peek(first_byte(3)) == session_content::message);
		CHECK(turn::peek(first_byte(4)) == session_content::other);
		CHECK(turn::peek(first_byte(63)) == session_content::other);
		CHECK(turn::peek(first_byte(64)) == session_content::data);
		CHECK(turn::peek(first_byte(79)) == session_content::data);
		CHECK(turn::peek(first_byte(80)) == session_content::other);
		CHECK(turn::peek(first_byte(255)) == session_content::other);
		CHECK(turn::peek(turner_test::turn_message::allocate_request) == session_content::message);
		CHECK(turn::peek(turner_test::bytes("40010000")) == session_content::data);
	}

	SECTION("parse_channel_data")
	{
		const auto kind = GENERATE(transport::datagram, transport::stream);
		CAPTURE(kind);

		SECTION("padded")
		{
			static constexpr auto bytes = turner_test::bytes("40010005" "68656c6c" "6f000000");
			const auto message = turn::parse_channel_data(bytes, bytes.size(), kind);
			REQUIRE(message);
			CHECK(message->channel() == 0x4001);
			CHECK(message->size() == bytes.size());
			CHECK(message->payload().data() == bytes.data() + 4);
			CHECK(message->payload().size() == 5);
		}

		SECTION("empty payload")
		{
			static constexpr auto bytes = turner_test::bytes("40010000");
			const auto message = turn::parse_channel_data(bytes, bytes.size(), kind);
			REQUIRE(message);
			CHECK(message->size() == 4);
			CHECK(message->payload().empty());
			CHECK(message->payload().data() == bytes.data() + 4);
		}

		SECTION("following bytes")
		{
			static constexpr auto bytes = turner_test::bytes("40010001" "61000000" "ffffffff");
			const auto message = turn::parse_channel_data(bytes, bytes.size(), kind);
			REQUIRE(message);
			CHECK(message->size() == 8);
		}

		SECTION("bytes beyond received are not used")
		{
			static constexpr auto bytes = turner_test::bytes("40010004" "61626364");
			CHECK(turn::parse_channel_data(bytes, 7, kind) == failed(turner::errc::incomplete));
		}

		SECTION("truncated header")
		{
			static constexpr auto bytes = turner_test::bytes("40010000");
			const auto received = GENERATE(range(size_t{0}, size_t{4}));
			CAPTURE(received);
			CHECK(turn::parse_channel_data(bytes, received, kind) == failed(turner::errc::incomplete));
		}

		SECTION("truncated payload")
		{
			static constexpr auto bytes = turner_test::bytes("40010005" "68656c6c");
			CHECK(turn::parse_channel_data(bytes, bytes.size(), kind) == failed(turner::errc::incomplete));
		}

		SECTION("channel number")
		{
			auto bytes = buffer_of(turner_test::bytes("00000000"));

			const auto valid = GENERATE(0x4000u, 0x4fffu);
			bytes[0] = static_cast<std::byte>(valid >> 8);
			bytes[1] = static_cast<std::byte>(valid);
			const auto message = turn::parse_channel_data(bytes, bytes.size(), kind);
			REQUIRE(message);
			CHECK(message->channel() == valid);

			const auto invalid = GENERATE(0x3fffu, 0x5000u, 0x7fffu, 0xffffu);
			bytes[0] = static_cast<std::byte>(invalid >> 8);
			bytes[1] = static_cast<std::byte>(invalid);
			CHECK(turn::parse_channel_data(bytes, bytes.size(), kind)
				==
				failed(turner::errc::unexpected_message_type)
			);
		}
	}

	SECTION("parse_channel_data: padding")
	{
		static constexpr auto bytes = turner_test::bytes("40010005" "68656c6c" "6f000000");
		const auto received = GENERATE(size_t{9}, size_t{10}, size_t{11});
		CAPTURE(received);

		CHECK(turn::parse_channel_data(bytes, received, transport::stream) == failed(turner::errc::incomplete));

		const auto message = turn::parse_channel_data(bytes, received, transport::datagram);
		REQUIRE(message);
		CHECK(message->size() == received);
		CHECK(message->payload().size() == 5);
	}

	SECTION("parse_channel_data: stream of messages")
	{
		const auto &request = turner_test::turn_message::allocate_request;
		static constexpr auto channel_data = turner_test::bytes("40010005" "68656c6c" "6f000000");

		auto stream = buffer_of(request);
		stream.insert(stream.end(), channel_data.begin(), channel_data.end());
		stream.insert(stream.end(), request.begin(), request.end());

		const auto received = GENERATE_COPY(range(size_t{0}, stream.size() + 1));
		CAPTURE(received);

		size_t consumed = 0;
		size_t messages = 0;
		size_t frames = 0;
		while (true)
		{
			const auto rest = std::span{stream}.subspan(consumed);
			const auto available = received - consumed;
			const auto kind = turn::peek(rest.first(available));
			if (kind == session_content::message)
			{
				const auto message = turn::parse(rest, available);
				if (!message)
				{
					CHECK(message.error() == turner::errc::incomplete);
					break;
				}
				consumed += message->size();
				++messages;
			}
			else if (kind == session_content::data)
			{
				const auto message = turn::parse_channel_data(rest, available, transport::stream);
				if (!message)
				{
					CHECK(message.error() == turner::errc::incomplete);
					break;
				}
				CHECK(message->payload().size() == 5);
				consumed += message->size();
				++frames;
			}
			else
			{
				CHECK(kind == session_content::need_more);
				CHECK(available == 0);
				break;
			}
		}

		const auto first_end = request.size();
		const auto second_end = first_end + channel_data.size();
		const auto third_end = second_end + request.size();
		CHECK(messages == size_t{received >= first_end} + size_t{received >= third_end});
		CHECK(frames == size_t{received >= second_end});
	}

	SECTION("make_channel_data")
	{
		const auto &c = GENERATE(from_range(payload_cases));
		CAPTURE(c.payload);

		auto buffer = make_buffer(128);
		const auto payload = place_payload(buffer, payload_offset, c.payload);
		const auto frame = turn::make_channel_data(buffer, 0x4001, payload);

		CHECK(hex(frame) == c.channel_data_hex);
		CHECK(frame.data() == buffer.data() + payload_offset - 4);
		check_only_frame_written(buffer, frame);

		const auto message = turn::parse_channel_data(frame, frame.size(), transport::stream);
		REQUIRE(message);
		CHECK(message->channel() == 0x4001);
		CHECK(message->size() == frame.size());
		CHECK(hex(message->payload()) == hex(as_bytes(c.payload)));
	}

	SECTION("make_data_indication")
	{
		const auto &c = GENERATE(from_range(payload_cases));
		const bool ipv6 = GENERATE(false, true);
		CAPTURE(c.payload, ipv6);

		const auto &peer = ipv6 ? ipv6_peer_address : peer_address;
		const auto length_hex = ipv6 ? c.ipv6_length_hex : c.ipv4_length_hex;
		const auto peer_hex = ipv6 ? ipv6_peer_hex : ipv4_peer_hex;
		const size_t prefix = ipv6 ? 48 : 36;

		auto buffer = make_buffer(128);
		const auto payload = place_payload(buffer, payload_offset, c.payload);
		const auto frame = turn::make_data_indication(buffer, stun_id, peer, payload);

		std::string expected{"0017"};
		expected.append(length_hex).append(id_hex).append(peer_hex).append(c.data_hex);
		CHECK(hex(frame) == expected);
		CHECK(frame.data() == buffer.data() + payload_offset - prefix);
		check_only_frame_written(buffer, frame);

		std::vector<std::byte> copy;
		const auto indication = parse_as<turn>(frame, copy);
		CHECK(indication.transaction_id() == stun_id);
		CHECK(indication.read(turn::xor_peer_address) == peer);
		const auto data = indication.read(turn::data);
		REQUIRE(data);
		CHECK(hex(*data) == hex(as_bytes(c.payload)));
	}

	SECTION("make_data_indication: existing vector")
	{
		auto buffer = make_buffer(128);
		const auto payload = place_payload(buffer, payload_offset, "hello");
		CHECK(hex(turn::make_data_indication(buffer, stun_id, peer_address, payload))
			==
			hex(turner_test::turn_message::data_indication)
		);
	}

	SECTION("max_payload")
	{
		std::vector<std::byte> buffer(turn::max_headroom + turn::max_payload + turn::max_tailroom, filler);
		const auto payload = std::span<const std::byte>{buffer}.subspan(turn::max_headroom, turn::max_payload);

		const auto indication_frame = turn::make_data_indication(buffer, stun_id, ipv6_peer_address, payload);
		CHECK(indication_frame.size() == buffer.size() - turn::max_tailroom);
		CHECK(hex(indication_frame.first(4)) == "0017fffc");

		std::vector<std::byte> copy;
		const auto indication = parse_as<turn>(indication_frame, copy);
		const auto data = indication.read(turn::data);
		REQUIRE(data);
		CHECK(data->size() == turn::max_payload);

		const auto channel_frame = turn::make_channel_data(buffer, 0x4001, payload);
		CHECK(hex(channel_frame.first(4)) == "4001ffe0");
		const auto message = turn::parse_channel_data(channel_frame, channel_frame.size(), transport::stream);
		REQUIRE(message);
		CHECK(message->payload().size() == turn::max_payload);
	}

	SECTION("allocate: read request")
	{
		auto plain_buffer = buffer_of(turner_test::turn_message::allocate_request);
		const auto plain = parse<turn>(plain_buffer).read<turn::allocate::request>();
		REQUIRE(plain);
		CHECK(plain->requested_transport == turner::transport_protocol::udp);
		CHECK_FALSE(plain->lifetime);

		auto flag_buffer = buffer_of(turner_test::turn_message::allocate_request_dont_fragment);
		const auto flagged = parse<turn>(flag_buffer);
		CHECK(flagged.read<turn::allocate::request>());
		CHECK(flagged.read(turn::dont_fragment));
	}

	SECTION("allocate: read and write success")
	{
		auto buffer = buffer_of(turner_test::turn_message::allocate_success);
		const auto success = parse<turn>(buffer).read<turn::allocate::success>();
		REQUIRE(success);
		REQUIRE(success->xor_relayed_address.size() == 1);
		CHECK(success->xor_relayed_address[0] == peer_address);
		CHECK(success->lifetime == 600s);
		CHECK(success->xor_mapped_address == peer_address);
		CHECK_FALSE(success->address_error_code);

		auto written = make_buffer();
		const auto message = turner::message_writer<turn>
		{
			written,
			stun_id,
			turn::allocate::success
			{
				.xor_relayed_address = {peer_address},
				.lifetime = 600s,
				.xor_mapped_address = peer_address,
			}
		}
		.finish();
		CHECK(hex(message) == hex(turner_test::turn_message::allocate_success));
	}

	SECTION("allocate: round trip with all fields")
	{
		auto request_buffer = make_buffer();
		const auto request_message = turner::message_writer<turn>
		{
			request_buffer,
			stun_id,
			turn::allocate::request
			{
				.requested_transport = turner::transport_protocol::udp,
				.lifetime = 300s,
				.requested_address_family = turner::address_family::v4,
				.additional_address_family = turner::address_family::v6,
			}
		}
		.finish();
		REQUIRE(request_message);

		std::vector<std::byte> request_copy;
		const auto request = parse_as<turn>(*request_message, request_copy).read<turn::allocate::request>();
		REQUIRE(request);
		REQUIRE(request->lifetime);
		CHECK(*request->lifetime == 300s);
		REQUIRE(request->requested_address_family);
		CHECK(*request->requested_address_family == turner::address_family::v4);
		REQUIRE(request->additional_address_family);
		CHECK(*request->additional_address_family == turner::address_family::v6);

		auto success_buffer = make_buffer();
		const auto success_message = turner::message_writer<turn>
		{
			success_buffer,
			stun_id,
			turn::allocate::success
			{
				.xor_relayed_address = {peer_address, turner_test::rfc5769_ipv6_address},
				.lifetime = 600s,
				.xor_mapped_address = peer_address,
				.address_error_code = turn::address_error
				{
					.family = turner::address_family::v6,
					.error = turner::protocol_errc::insufficient_capacity,
				},
			}
		}
		.finish();
		REQUIRE(success_message);

		std::vector<std::byte> success_copy;
		const auto success = parse_as<turn>(*success_message, success_copy).read<turn::allocate::success>();
		REQUIRE(success);
		REQUIRE(success->xor_relayed_address.size() == 2);
		CHECK(success->xor_relayed_address[0] == peer_address);
		CHECK(success->xor_relayed_address[1] == turner_test::rfc5769_ipv6_address);
		REQUIRE(success->address_error_code);
		CHECK(success->address_error_code->family == turner::address_family::v6);
		CHECK(success->address_error_code->error == turner::protocol_errc::insufficient_capacity);
	}

	SECTION("allocate: read challenge")
	{
		auto buffer = buffer_of(turner_test::turn_message::allocate_error);
		const auto response = parse<turn>(buffer);
		const auto failure = response.read<turn::allocate::failure>();
		REQUIRE(failure);
		CHECK(failure->error_code == turner::protocol_errc::unauthorized);
		const auto challenge = response.read<stun::challenge>();
		REQUIRE(challenge);
		CHECK(challenge->realm == "example.org");
		CHECK(challenge->nonce == "nonce");
	}

	SECTION("allocate: unknown")
	{
		auto buffer = make_buffer();
		REQUIRE(
			turner::message_writer<turn>
			{
				buffer,
				stun_id,
				turn::allocate::request{.requested_transport = turner::transport_protocol::udp}
			}
			.write(stun::credentials{.username = "user"})
			.finish()
		);
		auto copy = buffer;
		const auto known = parse<turn>(copy).unknown<turn::allocate::request, stun::credentials>();
		CHECK_FALSE(known);

		auto with_even_port = buffer_of(turner_test::turn_message::allocate_request);
		turner_test::append<turn>(with_even_port, 0x0018, "\x80");
		CHECK(parse<turn>(with_even_port).unknown<turn::allocate::request, stun::credentials>()
			==
			turner::attribute_type_list{{0x0018}}
		);

		auto with_dont_fragment = buffer_of(turner_test::turn_message::allocate_request_dont_fragment);
		CHECK(parse<turn>(with_dont_fragment).unknown<turn::allocate::request, stun::credentials>()
			==
			turner::attribute_type_list{{0x001a}}
		);

		auto send = make_buffer();
		const auto send_message = turner::message_writer<turn>
		{
			send,
			stun_id,
			turn::send_indication::indication{.xor_peer_address = peer_address, .data = as_bytes("hello")}
		}
		.write(turn::dont_fragment)
		.finish();
		REQUIRE(send_message);
		std::vector<std::byte> send_copy;
		CHECK(parse_as<turn>(*send_message, send_copy).unknown<turn::send_indication::indication>()
			==
			turner::attribute_type_list{{0x001a}}
		);
	}

	SECTION("refresh")
	{
		auto buffer = buffer_of(turner_test::turn_message::refresh_request);
		const auto request = parse<turn>(buffer).read<turn::refresh::request>();
		REQUIRE(request);
		REQUIRE(request->lifetime);
		CHECK(*request->lifetime == 0s);

		auto written = make_buffer();
		const auto request_message = turner::message_writer<turn>
		{
			written,
			stun_id,
			turn::refresh::request{.lifetime = 0s}
		}
		.finish();
		CHECK(hex(request_message) == hex(turner_test::turn_message::refresh_request));

		const auto family_message = turner::message_writer<turn>
		{
			written,
			stun_id,
			turn::refresh::request{.requested_address_family = turner::address_family::v6}
		}
		.finish();
		REQUIRE(family_message);
		std::vector<std::byte> family_copy;
		const auto family = parse_as<turn>(*family_message, family_copy).read<turn::refresh::request>();
		REQUIRE(family);
		CHECK_FALSE(family->lifetime);
		REQUIRE(family->requested_address_family);
		CHECK(*family->requested_address_family == turner::address_family::v6);

		const auto failure = turner::message_writer<turn>
		{
			written,
			stun_id,
			turn::refresh::failure{.error_code = turner::protocol_errc::unauthorized}
		}
		.finish();
		CHECK(hex(failure) == hex(turner_test::turn_message::refresh_error));

		const auto success = turner::message_writer<turn>
		{
			written,
			stun_id,
			turn::refresh::success{.lifetime = 600s}
		}
		.finish();
		REQUIRE(success);
		std::vector<std::byte> copy;
		const auto read = parse_as<turn>(*success, copy).read<turn::refresh::success>();
		REQUIRE(read);
		CHECK(read->lifetime == 600s);
	}

	SECTION("send and data indications")
	{
		auto send_buffer = buffer_of(turner_test::turn_message::send_indication);
		const auto send = parse<turn>(send_buffer).read<turn::send_indication::indication>();
		REQUIRE(send);
		CHECK(send->xor_peer_address == peer_address);
		CHECK(std::ranges::equal(*send->data, as_bytes("hello")));

		auto data_buffer = buffer_of(turner_test::turn_message::data_indication);
		const auto data = parse<turn>(data_buffer).read<turn::data_indication::indication>();
		REQUIRE(data);
		CHECK(data->xor_peer_address == peer_address);
		CHECK(std::ranges::equal(*data->data, as_bytes("hello")));

		auto written = make_buffer();
		CHECK(hex(turner::message_writer<turn>
		{
			written,
			stun_id,
			turn::send_indication::indication{.xor_peer_address = peer_address, .data = as_bytes("hello")}
		}
		.finish()) == hex(turner_test::turn_message::send_indication));
		CHECK(hex(turner::message_writer<turn>
		{
			written,
			stun_id,
			turn::data_indication::indication{.xor_peer_address = peer_address, .data = as_bytes("hello")}
		}
		.finish()) == hex(turner_test::turn_message::data_indication));

		const auto fragment_message = turner::message_writer<turn>
		{
			written,
			stun_id,
			turn::send_indication::indication{.xor_peer_address = peer_address, .data = as_bytes("hello")}
		}
		.write(turn::dont_fragment)
		.finish();
		REQUIRE(fragment_message);
		std::vector<std::byte> fragment_copy;
		const auto fragment = parse_as<turn>(*fragment_message, fragment_copy);
		CHECK(fragment.read<turn::send_indication::indication>());
		CHECK(fragment.read(turn::dont_fragment));
	}

	SECTION("data indication: ICMP")
	{
		auto buffer = make_buffer();
		const auto message = turner::message_writer<turn>
		{
			buffer,
			stun_id,
			turn::data_indication::indication::type
		}
		.write(turn::xor_peer_address, peer_address)
		.finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		CHECK(parse_as<turn>(*message, copy).read<turn::data_indication::indication>()
			==
			failed(turner::errc::attribute_not_found)
		);
	}

	SECTION("create_permission")
	{
		auto buffer = buffer_of(turner_test::turn_message::create_permission_request);
		const auto request = parse<turn>(buffer).read<turn::create_permission::request>();
		REQUIRE(request);
		CHECK(request->xor_peer_address == peer_address);

		auto written = make_buffer();
		CHECK(hex(turner::message_writer<turn>
		{
			written,
			stun_id,
			turn::create_permission::request{.xor_peer_address = peer_address}
		}
		.finish()) == hex(turner_test::turn_message::create_permission_request));
		CHECK(hex(turner::message_writer<turn>{written, stun_id, turn::create_permission::success{}}.finish())
			==
			hex(turner_test::turn_message::create_permission_success)
		);

		auto error_buffer = buffer_of(turner_test::turn_message::create_permission_error);
		const auto failure = parse<turn>(error_buffer).read<turn::create_permission::failure>();
		REQUIRE(failure);
		CHECK(failure->error_code == turner::protocol_errc::unauthorized);
	}

	SECTION("create_permission: several peers")
	{
		auto buffer = make_buffer();
		const auto message = turner::message_writer<turn>
		{
			buffer,
			stun_id,
			turn::create_permission::request{.xor_peer_address = peer_address}
		}
		.write(turn::xor_peer_address, ipv6_peer_address)
		.finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		const auto reader = parse_as<turn>(*message, copy);
		const auto request = reader.read<turn::create_permission::request>();
		REQUIRE(request);
		CHECK(request->xor_peer_address == peer_address);
		const auto peers = reader.read_each(turn::xor_peer_address);
		CHECK(std::ranges::distance(peers) == 2);
	}

	SECTION("create_permission: no peer")
	{
		auto buffer = make_buffer();
		const auto message = turner::message_writer<turn>
		{
			buffer,
			stun_id,
			turn::create_permission::request::type
		}
		.finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		CHECK(parse_as<turn>(*message, copy).read<turn::create_permission::request>()
			==
			failed(turner::errc::attribute_not_found)
		);
	}

	SECTION("channel_bind")
	{
		auto buffer = buffer_of(turner_test::turn_message::channel_bind_request);
		const auto request = parse<turn>(buffer).read<turn::channel_bind::request>();
		REQUIRE(request);
		CHECK(request->channel_number == 0x4000);
		CHECK(request->xor_peer_address == peer_address);

		auto written = make_buffer();
		CHECK(hex(turner::message_writer<turn>
		{
			written,
			stun_id,
			turn::channel_bind::request
			{
				.channel_number = uint16_t{0x4000},
				.xor_peer_address = peer_address,
			}
		}
		.finish()) == hex(turner_test::turn_message::channel_bind_request));
		CHECK(hex(turner::message_writer<turn>{written, stun_id, turn::channel_bind::success{}}.finish())
			==
			hex(turner_test::turn_message::channel_bind_success)
		);
	}
}

} // namespace
