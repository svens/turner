#include <turner/test.hpp>
#include <turner/reader.hpp>
#include <turner/__wire.hpp>
#include <turner/error.hpp>
#include <turner/field.hpp>
#include <turner/integrity.hpp>
#include <turner/method.hpp>
#include <turner/msturn.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <turner/writer.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{

using turner_test::append;
using turner_test::buffer_of;
using turner_test::failed;
using turner_test::garbage;
using turner_test::make_buffer;
using turner_test::msturn_id;
using turner_test::parse;
using turner_test::parse_as;
using turner_test::stun_id;

static_assert(!std::is_default_constructible_v<turner::message_reader<turner::turn>>);
static_assert(!std::constructible_from<turner::message_reader<turner::turn>, std::span<std::byte>>);
static_assert(!std::constructible_from<turner::message_reader<turner::turn>, turner::message_reader<turner::stun>>);
static_assert(std::is_trivially_copy_constructible_v<turner::message_reader<turner::turn>>);

template <typename Protocol, typename Key>
concept can_verify = requires(const turner::message_reader<Protocol> &message, Key &key)
{
	{ message.verify(key) } noexcept -> std::same_as<pal::result<void>>;
};

static_assert(can_verify<turner::stun, turner::stun::integrity_key>);
static_assert(can_verify<turner::turn, turner::turn::integrity_key>);
static_assert(can_verify<turner::turn, turner::stun::integrity_key>);
static_assert(can_verify<turner::msturn, turner::msturn::integrity_key>);
static_assert(!can_verify<turner::stun, turner::msturn::integrity_key>);
static_assert(!can_verify<turner::turn, turner::msturn::integrity_key>);
static_assert(!can_verify<turner::msturn, turner::stun::integrity_key>);
static_assert(!can_verify<turner::turn, const turner::stun::integrity_key>);

template <typename Protocol, typename Content>
concept can_read_content = requires(const turner::message_reader<Protocol> &message)
{
	{ message.template read<Content>() } -> std::same_as<pal::result<Content>>;
};

struct stun_content
{
	turner::required<turner::stun::username> username;
};

struct turn_content
{
	turner::required<turner::turn::lifetime> lifetime;
	turner::optional<turner::stun::realm> realm{};
};

struct msturn_content
{
	turner::optional<turner::msturn::lifetime> lifetime{};
};

struct not_content
{
	turner::required<turner::turn::lifetime> lifetime;
	int other;
};

static_assert(can_read_content<turner::stun, stun_content>);
static_assert(can_read_content<turner::turn, stun_content>);
static_assert(can_read_content<turner::turn, turn_content>);
static_assert(can_read_content<turner::msturn, msturn_content>);
static_assert(!can_read_content<turner::stun, turn_content>);
static_assert(!can_read_content<turner::msturn, stun_content>);
static_assert(!can_read_content<turner::turn, msturn_content>);
static_assert(!can_read_content<turner::turn, not_content>);

struct msturn_ping: turner::method<turner::msturn, 0x001, msturn_ping>
{
	struct request: request_type
	{
	};
};

struct stun_ping: turner::method<turner::stun, 0x001, stun_ping>
{
	struct request: request_type
	{
	};
};

static_assert(can_read_content<turner::msturn, msturn_ping::request>);
static_assert(!can_read_content<turner::stun, msturn_ping::request>);
static_assert(can_read_content<turner::turn, stun_ping::request>);
static_assert(!can_read_content<turner::msturn, stun_ping::request>);

template <typename Protocol, typename Content>
concept can_respond = requires(turner::message_reader<Protocol> message, const Content &content)
{
	{ std::move(message).to_response(content) } -> std::same_as<turner::message_writer<Protocol>>;
};

template <typename Protocol, turner::message_class Class, typename Content>
concept can_respond_as = requires(turner::message_reader<Protocol> message, const Content &content)
{
	{ std::move(message).template to_response<Class>(content) } -> std::same_as<turner::message_writer<Protocol>>;
};

template <typename Protocol, typename Content>
concept can_respond_from_lvalue = requires(turner::message_reader<Protocol> &message, const Content &content)
{
	message.to_response(content);
};

template <typename Protocol, uint16_t Number>
struct echo_method: turner::method<Protocol, Number, echo_method<Protocol, Number>>
{
	using base = turner::method<Protocol, Number, echo_method<Protocol, Number>>;

	struct request: base::request_type
	{
	};

	struct success: base::success_type
	{
		turner::required<Protocol::realm> realm;
	};

	struct failure: base::failure_type
	{
		turner::required<Protocol::error_code> error_code;
	};

	struct indication: base::indication_type
	{
	};
};

using stun_echo = echo_method<turner::stun, 0x002>;
using msturn_echo = echo_method<turner::msturn, 0x010>;

using enum turner::message_class;

struct hiding_method: turner::method<turner::stun, 0x003, hiding_method>
{
	struct success: success_type
	{
		turner::optional<turner::stun::realm> method_type{};
		turner::optional<turner::stun::nonce> type{};
	};
};

static_assert(can_respond<turner::stun, hiding_method::success>);
static_assert(can_respond<turner::stun, stun_echo::success>);
static_assert(can_respond<turner::turn, stun_echo::success>);
static_assert(can_respond<turner::stun, stun_echo::failure>);
static_assert(!can_respond<turner::stun, stun_echo::request>);
static_assert(!can_respond<turner::stun, stun_echo::indication>);
static_assert(can_respond<turner::msturn, msturn_echo::success>);
static_assert(can_respond<turner::msturn, msturn_echo::failure>);
static_assert(!can_respond<turner::msturn, msturn_echo::request>);
static_assert(!can_respond<turner::msturn, msturn_echo::indication>);
static_assert(!can_respond<turner::msturn, stun_echo::success>);
static_assert(!can_respond<turner::stun, msturn_echo::success>);
static_assert(!can_respond<turner::stun, stun_content>);
static_assert(can_respond_as<turner::stun, success, stun_content>);
static_assert(can_respond_as<turner::stun, failure, stun_content>);
static_assert(can_respond_as<turner::turn, failure, stun_content>);
static_assert(!can_respond_as<turner::stun, request, stun_content>);
static_assert(!can_respond_as<turner::stun, indication, stun_content>);
static_assert(!can_respond_as<turner::stun, success, turn_content>);
static_assert(!can_respond_as<turner::stun, success, stun_echo::success>);
static_assert(!can_respond_as<turner::stun, failure, stun_echo::success>);
static_assert(!can_respond_from_lvalue<turner::stun, stun_echo::success>);

template <typename Protocol, uint16_t Type>
constexpr auto text_attribute = turner::attribute<Protocol, turner::string_value<16>, Type>;

template <typename Protocol>
constexpr auto required_attribute = text_attribute<Protocol, 0x8080>;

template <typename Protocol>
constexpr auto optional_attribute = text_attribute<Protocol, 0x8081>;

template <typename Protocol>
constexpr auto repeated_attribute = text_attribute<Protocol, 0x8082>;

template <typename Protocol>
constexpr auto other_attribute = text_attribute<Protocol, 0x8083>;

template <typename Protocol, uint16_t Type>
	requires (Type < 0x8000)
constexpr auto comprehension_required_attribute = text_attribute<Protocol, Type>;

struct sample
{
	std::string_view name;
	std::span<const std::byte> bytes;
	uint16_t type;
};

struct malformed
{
	std::string_view name;
	std::span<const std::byte> bytes;
	turner::errc error;
};

#define __turner_test_sample(Namespace, Name, Type) \
	sample{#Namespace "/" #Name, turner_test::Namespace::Name, Type}

#define __turner_test_malformed(Name, Error) \
	malformed{#Name, Name, turner::errc::Error}

struct stun
{
	using protocol_type = turner::stun;
	static constexpr uint16_t message_type = 0x0001;
	static constexpr auto &transaction_id = stun_id;
	static constexpr auto attribute = turner::stun::username;
	static constexpr auto &without_attributes = turner_test::stun_message::binding_indication;

	static constexpr sample samples[] =
	{
		__turner_test_sample(rfc5769, request, 0x0001),
		__turner_test_sample(rfc5769, ipv4_response, 0x0101),
		__turner_test_sample(rfc5769, ipv6_response, 0x0101),
		__turner_test_sample(rfc5769, long_term_request, 0x0001),
		__turner_test_sample(stun_message, binding_indication, 0x0011),
		__turner_test_sample(stun_message, binding_error, 0x0111),
		__turner_test_sample(stun_message, binding_request_fingerprint, 0x0001),
		__turner_test_sample(stun_message, binding_request_software_fingerprint, 0x0001),
		__turner_test_sample(integrity_message, stun_sha1, 0x0001),
		__turner_test_sample(integrity_message, stun_sha256, 0x0001),
		__turner_test_sample(integrity_message, stun_sha1_fingerprint, 0x0001),
		__turner_test_sample(integrity_message, stun_sha256_fingerprint, 0x0001),
		__turner_test_sample(integrity_message, stun_sha1_sha256, 0x0001),
		__turner_test_sample(integrity_message, stun_sha1_software, 0x0001),
		__turner_test_sample(integrity_message, stun_sha1_twice, 0x0001),
		__turner_test_sample(integrity_message, turn_allocate_sha1, 0x0003),
		__turner_test_sample(turn_message, allocate_request, 0x0003),
		__turner_test_sample(turn_message, allocate_request_dont_fragment, 0x0003),
		__turner_test_sample(turn_message, allocate_success, 0x0103),
		__turner_test_sample(turn_message, allocate_error, 0x0113),
		__turner_test_sample(turn_message, refresh_request, 0x0004),
		__turner_test_sample(turn_message, refresh_success, 0x0104),
		__turner_test_sample(turn_message, refresh_error, 0x0114),
		__turner_test_sample(turn_message, send_indication, 0x0016),
		__turner_test_sample(turn_message, data_indication, 0x0017),
		__turner_test_sample(turn_message, create_permission_request, 0x0008),
		__turner_test_sample(turn_message, create_permission_success, 0x0108),
		__turner_test_sample(turn_message, create_permission_error, 0x0118),
		__turner_test_sample(turn_message, channel_bind_request, 0x0009),
		__turner_test_sample(turn_message, channel_bind_success, 0x0109),
		__turner_test_sample(turn_message, channel_bind_error, 0x0119),
	};

	static constexpr auto length_misaligned_by_1 = turner_test::bytes(
		"00030009" "2112a442" "01020304" "05060708" "090a0b0c"
		"00190004" "11000000"
	);

	static constexpr auto length_misaligned_by_2 = turner_test::bytes(
		"0003000a" "2112a442" "01020304" "05060708" "090a0b0c"
		"00190004" "11000000"
	);

	static constexpr auto length_misaligned_by_3 = turner_test::bytes(
		"0003000b" "2112a442" "01020304" "05060708" "090a0b0c"
		"00190004" "11000000"
	);

	static constexpr auto length_cuts_attribute = turner_test::bytes(
		"00030004" "2112a442" "01020304" "05060708" "090a0b0c"
		"00190004" "11000000"
	);

	static constexpr auto attribute_exceeds_message = turner_test::bytes(
		"00030008" "2112a442" "01020304" "05060708" "090a0b0c"
		"00190008" "11000000"
	);

	static constexpr auto attribute_padding_exceeds_message = turner_test::bytes(
		"00030008" "2112a442" "01020304" "05060708" "090a0b0c"
		"00190005" "11000000"
	);

	static constexpr auto attribute_max_length = turner_test::bytes(
		"00030008" "2112a442" "01020304" "05060708" "090a0b0c"
		"0019ffff" "11000000"
	);

	static constexpr auto fingerprint_not_last = turner_test::bytes(
		"00010010" "2112a442" "01020304" "05060708" "090a0b0c"
		"80280004" "aa612f2f"
		"80220003" "61626300"
	);

	static constexpr auto fingerprint_twice = turner_test::bytes(
		"00010010" "2112a442" "01020304" "05060708" "090a0b0c"
		"80280004" "aa612f2f"
		"80280004" "aa612f2f"
	);

	static constexpr auto fingerprint_not_last_with_bad_length = turner_test::bytes(
		"0001000c" "2112a442" "01020304" "05060708" "090a0b0c"
		"80280000"
		"80220003" "61626300"
	);

	static constexpr auto fingerprint_length_0 = turner_test::bytes(
		"00010004" "2112a442" "01020304" "05060708" "090a0b0c"
		"80280000"
	);

	static constexpr auto fingerprint_length_3 = turner_test::bytes(
		"00010008" "2112a442" "01020304" "05060708" "090a0b0c"
		"80280003" "5b20f900"
	);

	static constexpr auto fingerprint_length_8 = turner_test::bytes(
		"0001000c" "2112a442" "01020304" "05060708" "090a0b0c"
		"80280008" "5b20f9cc" "00000000"
	);

	static constexpr auto fingerprint_mismatch = turner_test::bytes(
		"00010008" "2112a442" "01020304" "05060708" "090a0b0c"
		"80280004" "5b20f9cd"
	);

	static constexpr auto integrity_length_16 = turner_test::bytes(
		"00010014" "2112a442" "01020304" "05060708" "090a0b0c"
		"00080010" "00000000" "00000000" "00000000" "00000000"
	);

	static constexpr auto integrity_after_fingerprint = turner_test::bytes(
		"00010020" "2112a442" "01020304" "05060708" "090a0b0c"
		"80280004" "00000000"
		"00080014" "00000000" "00000000" "00000000" "00000000" "00000000"
	);

	static constexpr auto integrity_sha256_length_20 = turner_test::bytes(
		"00010018" "2112a442" "01020304" "05060708" "090a0b0c"
		"001c0014" "00000000" "00000000" "00000000" "00000000" "00000000"
	);

	static constexpr auto integrity_sha256_after_sha1_length_20 = turner_test::bytes(
		"00010030" "2112a442" "01020304" "05060708" "090a0b0c"
		"00080014" "00000000" "00000000" "00000000" "00000000" "00000000"
		"001c0014" "00000000" "00000000" "00000000" "00000000" "00000000"
	);

	static constexpr malformed malformed_messages[] =
	{
		__turner_test_malformed(length_misaligned_by_1, unexpected_message_length),
		__turner_test_malformed(length_misaligned_by_2, unexpected_message_length),
		__turner_test_malformed(length_misaligned_by_3, unexpected_message_length),
		__turner_test_malformed(length_cuts_attribute, unexpected_attribute_length),
		__turner_test_malformed(attribute_exceeds_message, unexpected_attribute_length),
		__turner_test_malformed(attribute_padding_exceeds_message, unexpected_attribute_length),
		__turner_test_malformed(attribute_max_length, unexpected_attribute_length),
		__turner_test_malformed(fingerprint_not_last, fingerprint_not_last),
		__turner_test_malformed(fingerprint_twice, fingerprint_not_last),
		__turner_test_malformed(fingerprint_not_last_with_bad_length, fingerprint_not_last),
		__turner_test_malformed(fingerprint_length_0, unexpected_attribute_length),
		__turner_test_malformed(fingerprint_length_3, unexpected_attribute_length),
		__turner_test_malformed(fingerprint_length_8, unexpected_attribute_length),
		__turner_test_malformed(fingerprint_mismatch, fingerprint_mismatch),
		__turner_test_malformed(integrity_after_fingerprint, fingerprint_not_last),
		__turner_test_malformed(integrity_length_16, unexpected_attribute_length),
		__turner_test_malformed(integrity_sha256_length_20, unexpected_attribute_length),
		__turner_test_malformed(integrity_sha256_after_sha1_length_20, unexpected_attribute_length),
	};
};

struct turn: stun
{
	using protocol_type = turner::turn;
	static constexpr uint16_t message_type = 0x0003;
};

struct msturn
{
	using protocol_type = turner::msturn;
	static constexpr uint16_t message_type = 0x0003;
	static constexpr auto &transaction_id = msturn_id;
	static constexpr auto attribute = turner::msturn::realm;
	static constexpr auto &without_attributes = turner_test::msturn_message::set_active_destination_success;

	static constexpr sample samples[] =
	{
		__turner_test_sample(msturn_message, allocate_request, 0x0003),
		__turner_test_sample(msturn_message, allocate_request_empty_attributes, 0x0003),
		__turner_test_sample(msturn_message, allocate_success, 0x0103),
		__turner_test_sample(msturn_message, allocate_error, 0x0113),
		__turner_test_sample(msturn_message, send_request, 0x0004),
		__turner_test_sample(msturn_message, data_indication, 0x0115),
		__turner_test_sample(msturn_message, set_active_destination_request, 0x0006),
		__turner_test_sample(msturn_message, set_active_destination_success, 0x0106),
		__turner_test_sample(msturn_message, set_active_destination_error, 0x0116),
		__turner_test_sample(integrity_message, msturn_sha1, 0x0003),
		__turner_test_sample(integrity_message, msturn_sha256, 0x0003),
	};

	static constexpr auto length_zero = turner_test::bytes(
		"00060000" "2112a442" "01020304" "05060708" "090a0b0c"
		"000f0004" "72c64bc6"
	);

	static constexpr auto length_below_cookie = turner_test::bytes(
		"00060007" "2112a442" "01020304" "05060708" "090a0b0c"
		"000f0004" "72c64bc6"
	);

	static constexpr auto attribute_header_1_byte = turner_test::bytes(
		"00060009" "2112a442" "01020304" "05060708" "090a0b0c"
		"000f0004" "72c64bc6"
		"00"
	);

	static constexpr auto attribute_header_2_bytes = turner_test::bytes(
		"0006000a" "2112a442" "01020304" "05060708" "090a0b0c"
		"000f0004" "72c64bc6"
		"0011"
	);

	static constexpr auto attribute_header_3_bytes = turner_test::bytes(
		"0006000b" "2112a442" "01020304" "05060708" "090a0b0c"
		"000f0004" "72c64bc6"
		"001100"
	);

	static constexpr auto length_cuts_attribute = turner_test::bytes(
		"00060013" "2112a442" "01020304" "05060708" "090a0b0c"
		"000f0004" "72c64bc6"
		"00110008" "00010d96" "c0000201"
	);

	static constexpr auto attribute_exceeds_message = turner_test::bytes(
		"00060014" "2112a442" "01020304" "05060708" "090a0b0c"
		"000f0004" "72c64bc6"
		"00110009" "00010d96" "c0000201"
	);

	static constexpr auto attribute_max_length = turner_test::bytes(
		"00060014" "2112a442" "01020304" "05060708" "090a0b0c"
		"000f0004" "72c64bc6"
		"0011ffff" "00010d96" "c0000201"
	);

	static constexpr auto integrity_length_16 = turner_test::bytes(
		"0006001c" "2112a442" "01020304" "05060708" "090a0b0c"
		"000f0004" "72c64bc6"
		"00080010" "00000000" "00000000" "00000000" "00000000"
	);

	static constexpr auto integrity_not_last = turner_test::bytes(
		"00060024" "2112a442" "01020304" "05060708" "090a0b0c"
		"000f0004" "72c64bc6"
		"00080014" "00000000" "00000000" "00000000" "00000000" "00000000"
		"00110000"
	);

	static constexpr auto integrity_twice = turner_test::bytes(
		"00060038" "2112a442" "01020304" "05060708" "090a0b0c"
		"000f0004" "72c64bc6"
		"00080014" "00000000" "00000000" "00000000" "00000000" "00000000"
		"00080014" "00000000" "00000000" "00000000" "00000000" "00000000"
	);

	static constexpr malformed malformed_messages[] =
	{
		__turner_test_malformed(length_zero, unexpected_message_length),
		__turner_test_malformed(length_below_cookie, unexpected_message_length),
		__turner_test_malformed(attribute_header_1_byte, unexpected_attribute_length),
		__turner_test_malformed(attribute_header_2_bytes, unexpected_attribute_length),
		__turner_test_malformed(attribute_header_3_bytes, unexpected_attribute_length),
		__turner_test_malformed(length_cuts_attribute, unexpected_attribute_length),
		__turner_test_malformed(attribute_exceeds_message, unexpected_attribute_length),
		__turner_test_malformed(attribute_max_length, unexpected_attribute_length),
		__turner_test_malformed(integrity_length_16, unexpected_attribute_length),
		__turner_test_malformed(integrity_not_last, integrity_not_last),
		__turner_test_malformed(integrity_twice, integrity_not_last),
	};
};

#undef __turner_test_malformed
#undef __turner_test_sample

constexpr size_t trailing_size = 7;

TEMPLATE_TEST_CASE("reader", "", stun, turn, msturn)
{
	using Protocol = typename TestType::protocol_type;
	using writer_type = turner::message_writer<Protocol>;
	constexpr auto attribute = TestType::attribute;
	constexpr auto attributes_offset = turner::__wire::attributes_offset<Protocol>;
	constexpr bool has_fingerprint = requires { Protocol::fingerprint; };

	SECTION("parse")
	{
		const size_t first_bytes_size = (std::max)(
			Protocol::header_size,
			Protocol::cookie_offset + Protocol::cookie.size()
		);

		SECTION("valid")
		{
			const auto s = GENERATE(from_range(TestType::samples));
			CAPTURE(s.name);
			auto buffer = buffer_of(s.bytes);

			const auto message = Protocol::parse(buffer, buffer.size());
			REQUIRE(message);
			CHECK(message->size() == s.bytes.size());
			CHECK(message->type() == s.type);

			const auto &id = message->transaction_id();
			CHECK(static_cast<const void *>(id.data()) == buffer.data() + Protocol::transaction_id_offset);
			CHECK(std::ranges::equal(id, s.bytes.subspan(Protocol::transaction_id_offset, id.size())));
		}

		SECTION("trailing bytes")
		{
			const auto s = GENERATE(from_range(TestType::samples));
			CAPTURE(s.name);
			auto buffer = buffer_of(s.bytes, trailing_size);

			const auto message = Protocol::parse(buffer, buffer.size());
			REQUIRE(message);
			CHECK(message->size() == s.bytes.size());

			const auto without_trailing_bytes = Protocol::parse(buffer, s.bytes.size());
			REQUIRE(without_trailing_bytes);
			CHECK(without_trailing_bytes->size() == s.bytes.size());
		}

		SECTION("incomplete")
		{
			const auto s = GENERATE(from_range(TestType::samples));
			CAPTURE(s.name);

			auto whole = buffer_of(s.bytes, trailing_size);

			for (size_t received = 0; received < s.bytes.size(); ++received)
			{
				CAPTURE(received);

				auto prefix = buffer_of(s.bytes.first(received));
				const auto message = Protocol::parse(prefix, prefix.size());
				REQUIRE_FALSE(message);
				CHECK(message.error() == turner::errc::incomplete);

				const auto in_larger_buffer = Protocol::parse(whole, received);
				REQUIRE_FALSE(in_larger_buffer);
				CHECK(in_larger_buffer.error() == turner::errc::incomplete);
			}
		}

		SECTION("reserved type bits")
		{
			const auto s = GENERATE(from_range(TestType::samples));
			const auto bits = GENERATE(0x40, 0x80, 0xc0);
			CAPTURE(s.name, bits);
			auto buffer = buffer_of(s.bytes);
			buffer[0] |= static_cast<std::byte>(bits);

			const auto message = Protocol::parse(buffer, buffer.size());
			REQUIRE_FALSE(message);
			CHECK(message.error() == turner::errc::unexpected_message_type);

			const auto first_bytes = Protocol::parse(buffer, first_bytes_size);
			REQUIRE_FALSE(first_bytes);
			CHECK(first_bytes.error() == turner::errc::unexpected_message_type);
		}

		SECTION("magic cookie")
		{
			const auto s = GENERATE(from_range(TestType::samples));
			CAPTURE(s.name);

			for (size_t i = 0; i < Protocol::cookie.size(); ++i)
			{
				CAPTURE(i);
				auto buffer = buffer_of(s.bytes);
				buffer[Protocol::cookie_offset + i] ^= std::byte{0x01};

				const auto message = Protocol::parse(buffer, buffer.size());
				REQUIRE_FALSE(message);
				CHECK(message.error() == turner::errc::invalid_magic_cookie);

				const auto first_bytes = Protocol::parse(buffer, first_bytes_size);
				REQUIRE_FALSE(first_bytes);
				CHECK(first_bytes.error() == turner::errc::invalid_magic_cookie);
			}
		}

		SECTION("malformed")
		{
			const auto m = GENERATE(from_range(TestType::malformed_messages));
			CAPTURE(m.name);
			auto buffer = buffer_of(m.bytes);

			const auto message = Protocol::parse(buffer, buffer.size());
			REQUIRE_FALSE(message);
			CHECK(message.error() == m.error);

			auto with_trailing_bytes = buffer_of(m.bytes, trailing_size);
			const auto same = Protocol::parse(with_trailing_bytes, with_trailing_bytes.size());
			REQUIRE_FALSE(same);
			CHECK(same.error() == m.error);
		}

		if constexpr (has_fingerprint)
		{
			SECTION("fingerprint covered byte changed")
			{
				const auto offset = GENERATE(size_t{1}, size_t{10}, turner_test::rfc5769::request.size() - 9);
				CAPTURE(offset);
				auto buffer = buffer_of(turner_test::rfc5769::request);
				buffer[offset] ^= std::byte{0x01};

				const auto message = Protocol::parse(buffer, buffer.size());
				REQUIRE_FALSE(message);
				CHECK(message.error() == turner::errc::fingerprint_mismatch);
			}
		}
	}

	auto request_buffer = make_buffer();
	const auto request_message = writer_type{request_buffer, TestType::transaction_id, TestType::message_type}
		.write(attribute, "abcd")
		.finish()
	;
	REQUIRE(request_message);

	std::vector<std::byte> copy;

	SECTION("integrity")
	{
		using key_type = typename Protocol::integrity_key;

		auto sha1 = turner_test::sha1_key<Protocol>();
		auto sha256 = turner_test::sha256_key<Protocol>();

		SECTION("no integrity attribute")
		{
			const auto request = parse_as<Protocol>(*request_message, copy);
			CHECK(request.integrity() == turner::integrity_algorithm::none);
			CHECK(request.verify(sha1) == failed(turner::errc::integrity_missing));
			CHECK(request.verify(sha256) == failed(turner::errc::integrity_missing));
		}

		SECTION("integrity attribute")
		{
			const bool use_sha256 = GENERATE(false, true);
			CAPTURE(use_sha256);
			auto &key = use_sha256 ? sha256 : sha1;
			auto &other_algorithm_key = use_sha256 ? sha1 : sha256;
			auto other_key = use_sha256 ? key_type::sha256("other") : key_type::sha1("other");
			REQUIRE(other_key);

			auto message_buffer = make_buffer();
			const auto message = writer_type
			{
				message_buffer,
				TestType::transaction_id,
				TestType::message_type
			}
			.write(attribute, "abcd")
			.finish(key);
			REQUIRE(message);
			const auto request = parse_as<Protocol>(*message, copy);

			SECTION("algorithm")
			{
				const auto expected = use_sha256
					? turner::integrity_algorithm::sha256
					: turner::integrity_algorithm::sha1;
				CHECK(request.integrity() == expected);
			}

			SECTION("attributes end at integrity")
			{
				CHECK(std::ranges::distance(request.wire_attributes()) == 1);
				CHECK(request.read(attribute) == "abcd");
			}

			SECTION("verified")
			{
				CHECK(request.verify(key).has_value());
			}

			SECTION("other algorithm")
			{
				CHECK(request.verify(other_algorithm_key) == failed(turner::errc::integrity_missing));
			}

			SECTION("other key")
			{
				CHECK(request.verify(*other_key) == failed(turner::errc::integrity_mismatch));
			}

			SECTION("covered byte changed")
			{
				const auto offset = GENERATE(
					size_t{1},
					Protocol::transaction_id_offset,
					attributes_offset + 4
				);
				CAPTURE(offset);
				copy[offset] ^= std::byte{0x01};
				CHECK(request.verify(key) == failed(turner::errc::integrity_mismatch));
			}

			SECTION("integrity value changed")
			{
				copy.back() ^= std::byte{0x01};
				CHECK(request.verify(key) == failed(turner::errc::integrity_mismatch));
			}

			SECTION("key reuse")
			{
				CHECK(request.verify(key).has_value());
				CHECK(request.verify(key).has_value());

				copy.back() ^= std::byte{0x01};
				CHECK(request.verify(key) == failed(turner::errc::integrity_mismatch));
				copy.back() ^= std::byte{0x01};
				CHECK(request.verify(key).has_value());

				CHECK(request.verify(other_algorithm_key) == failed(turner::errc::integrity_missing));
				CHECK(request.verify(key).has_value());
			}
		}
	}
	SECTION("content")
	{
		constexpr auto required_text = required_attribute<Protocol>;
		constexpr auto optional_text = optional_attribute<Protocol>;
		constexpr auto repeated_text = repeated_attribute<Protocol>;
		constexpr auto other_text = other_attribute<Protocol>;
		const std::string malformed(decltype(required_text)::value_type::max_size + 1, 'x');
		auto buffer = buffer_of(TestType::without_attributes);
		const auto finish = [&]
		{
			buffer.resize(buffer.size() + trailing_size, garbage);
			return parse<Protocol>(buffer);
		};

		struct texts
		{
			turner::required<required_attribute<Protocol>> required_text;
			turner::optional<optional_attribute<Protocol>> optional_text{};
			turner::repeated<repeated_attribute<Protocol>, 2> repeated_text{};
		};

		struct echo: turner::method<Protocol, 0x001, echo>
		{
			using base = turner::method<Protocol, 0x001, echo>;

			struct request: base::request_type
			{
				turner::required<required_attribute<Protocol>> required_text;
			};

			struct success: base::success_type
			{
			};
		};

		SECTION("all present")
		{
			append<Protocol>(buffer, repeated_text.type, "c");
			append<Protocol>(buffer, required_text.type, "a");
			append<Protocol>(buffer, other_text.type, "1234");
			append<Protocol>(buffer, optional_text.type, "b");
			append<Protocol>(buffer, repeated_text.type, "d");
			const auto reader = finish();

			const auto value = reader.template read<texts>();
			REQUIRE(value);
			CHECK(value->required_text == "a");
			REQUIRE(value->optional_text);
			CHECK(*value->optional_text == "b");
			REQUIRE(value->repeated_text.size() == 2);
			CHECK(value->repeated_text[0] == "c");
			CHECK(value->repeated_text[1] == "d");
		}

		SECTION("optional absent, repeated empty")
		{
			append<Protocol>(buffer, required_text.type, "a");
			const auto reader = finish();

			const auto value = reader.template read<texts>();
			REQUIRE(value);
			CHECK(value->required_text == "a");
			CHECK_FALSE(value->optional_text);
			CHECK(value->repeated_text.empty());
		}

		SECTION("repeated partial")
		{
			append<Protocol>(buffer, required_text.type, "a");
			append<Protocol>(buffer, repeated_text.type, "c");
			const auto reader = finish();

			const auto value = reader.template read<texts>();
			REQUIRE(value);
			REQUIRE(value->repeated_text.size() == 1);
			CHECK(value->repeated_text[0] == "c");
		}

		SECTION("later occurrence not read")
		{
			append<Protocol>(buffer, required_text.type, "a");
			append<Protocol>(buffer, optional_text.type, "b");
			append<Protocol>(buffer, required_text.type, malformed);
			append<Protocol>(buffer, optional_text.type, malformed);
			const auto reader = finish();

			const auto value = reader.template read<texts>();
			REQUIRE(value);
			CHECK(value->required_text == "a");
			REQUIRE(value->optional_text);
			CHECK(*value->optional_text == "b");
		}

		SECTION("required missing")
		{
			append<Protocol>(buffer, optional_text.type, "b");
			const auto reader = finish();

			CHECK(reader.template read<texts>() == failed(turner::errc::attribute_not_found));
		}

		SECTION("malformed required")
		{
			append<Protocol>(buffer, required_text.type, malformed);
			append<Protocol>(buffer, required_text.type, "a");
			const auto reader = finish();

			CHECK(reader.template read<texts>() == failed(turner::errc::unexpected_attribute_length));
		}

		SECTION("malformed optional")
		{
			append<Protocol>(buffer, required_text.type, "a");
			append<Protocol>(buffer, optional_text.type, malformed);
			const auto reader = finish();

			CHECK(reader.template read<texts>() == failed(turner::errc::unexpected_attribute_length));
		}

		SECTION("repeated over capacity")
		{
			append<Protocol>(buffer, required_text.type, "a");
			append<Protocol>(buffer, repeated_text.type, "c");
			append<Protocol>(buffer, repeated_text.type, "d");
			append<Protocol>(buffer, repeated_text.type, "e");
			const auto reader = finish();

			CHECK(reader.template read<texts>() == failed(turner::errc::too_many_attributes));
		}

		SECTION("malformed after repeated over capacity")
		{
			append<Protocol>(buffer, repeated_text.type, "c");
			append<Protocol>(buffer, repeated_text.type, "d");
			append<Protocol>(buffer, repeated_text.type, "e");
			append<Protocol>(buffer, required_text.type, malformed);
			const auto reader = finish();

			CHECK(reader.template read<texts>() == failed(turner::errc::unexpected_attribute_length));
		}

		SECTION("malformed repeated past capacity")
		{
			append<Protocol>(buffer, required_text.type, "a");
			append<Protocol>(buffer, repeated_text.type, "c");
			append<Protocol>(buffer, repeated_text.type, "d");
			append<Protocol>(buffer, repeated_text.type, malformed);
			const auto reader = finish();

			CHECK(reader.template read<texts>() == failed(turner::errc::unexpected_attribute_length));
		}

		SECTION("repeated over capacity with required missing")
		{
			append<Protocol>(buffer, repeated_text.type, "c");
			append<Protocol>(buffer, repeated_text.type, "d");
			append<Protocol>(buffer, repeated_text.type, "e");
			const auto reader = finish();

			CHECK(reader.template read<texts>() == failed(turner::errc::too_many_attributes));
		}

		SECTION("method message")
		{
			append<Protocol>(buffer, required_text.type, "a");
			const auto reader = finish();

			const auto request = reader.template read<typename echo::request>();
			REQUIRE(request);
			CHECK(request->required_text == "a");
			CHECK(reader.template read<typename echo::success>());
		}

		SECTION("round trip")
		{
			auto written = make_buffer();
			const auto message = writer_type{written, TestType::transaction_id, TestType::message_type}
				.write(texts{.required_text = "a", .optional_text = "b", .repeated_text = {"c", "d"}})
				.finish()
			;
			REQUIRE(message);

			const auto value = parse_as<Protocol>(*message, copy).template read<texts>();
			REQUIRE(value);
			CHECK(value->required_text == "a");
			REQUIRE(value->optional_text);
			CHECK(*value->optional_text == "b");
			REQUIRE(value->repeated_text.size() == 2);
			CHECK(value->repeated_text[0] == "c");
			CHECK(value->repeated_text[1] == "d");
		}

		SECTION("no fields")
		{
			append<Protocol>(buffer, required_text.type, malformed);
			const auto reader = finish();

			CHECK(reader.template read<typename echo::success>());
		}
	}
	SECTION("unknown")
	{
		constexpr auto first = comprehension_required_attribute<Protocol, 0x0080>;
		constexpr auto second = comprehension_required_attribute<Protocol, 0x0081>;
		constexpr auto third = comprehension_required_attribute<Protocol, 0x0082>;
		auto buffer = buffer_of(TestType::without_attributes);
		append<Protocol>(buffer, third.type, "c");
		append<Protocol>(buffer, first.type, "a");
		append<Protocol>(buffer, other_attribute<Protocol>.type, "d");
		append<Protocol>(buffer, second.type, "b");
		append<Protocol>(buffer, third.type, "c");
		buffer.resize(buffer.size() + trailing_size, garbage);
		const auto reader = parse<Protocol>(buffer);

		struct first_content
		{
			turner::optional<comprehension_required_attribute<Protocol, 0x0080>> first{};
		};

		struct second_content
		{
			turner::required<comprehension_required_attribute<Protocol, 0x0081>> second;
		};

		struct ping: turner::method<Protocol, 0x001, ping>
		{
			using base = turner::method<Protocol, 0x001, ping>;

			struct request: base::request_type
			{
			};
		};

		SECTION("one content")
		{
			const auto unknown = reader.template unknown<first_content>();
			CHECK(unknown == turner::attribute_type_list{{third.type, second.type}});
			CHECK(unknown == reader.unknown(turner::attributes<first>));
		}

		SECTION("two contents")
		{
			const auto unknown = reader.template unknown<first_content, second_content>();
			CHECK(unknown == turner::attribute_type_list{{third.type}});
			CHECK(unknown == reader.unknown(turner::attributes<first, second>));
		}

		SECTION("content without fields")
		{
			CHECK(reader.template unknown<typename ping::request>()
				==
				turner::attribute_type_list{{third.type, first.type, second.type}}
			);
		}

		SECTION("all known")
		{
			struct third_content
			{
				turner::repeated<comprehension_required_attribute<Protocol, 0x0082>, 2> third{};
			};

			CHECK_FALSE(reader.template unknown<first_content, second_content, third_content>());
		}
	}
	SECTION("response")
	{
		constexpr auto required_text = required_attribute<Protocol>;
		constexpr auto optional_text = optional_attribute<Protocol>;
		const std::string long_text(decltype(required_text)::value_type::max_size, 'r');
		constexpr auto success_type = Protocol::message_type(
			Protocol::method_number(TestType::message_type),
			turner::message_class::success
		);
		constexpr auto failure_type = Protocol::message_type(
			Protocol::method_number(TestType::message_type),
			turner::message_class::failure
		);

		struct echo: turner::method<Protocol, 0x001, echo>
		{
			using base = turner::method<Protocol, 0x001, echo>;

			struct success: base::success_type
			{
				turner::required<required_attribute<Protocol>> required_text;
			};

			struct failure: base::failure_type
			{
				turner::required<required_attribute<Protocol>> required_text;
			};
		};

		struct standalone
		{
			turner::required<required_attribute<Protocol>> required_text;
		};

		struct ping: turner::method<Protocol, 0x002, ping>
		{
			using base = turner::method<Protocol, 0x002, ping>;

			struct success: base::success_type
			{
			};
		};

		auto buffer = make_buffer();
		const auto request_size = writer_type{buffer, TestType::transaction_id, TestType::message_type}
			.write(required_text, "a")
			.finish()
			.transform([](auto message) noexcept { return message.size(); })
		;
		REQUIRE(request_size);
		auto request = parse<Protocol>(buffer);

		SECTION("success")
		{
			const auto message = std::move(request)
				.to_response(typename echo::success{.required_text = long_text})
				.finish()
			;
			REQUIRE(message);
			CHECK(message->data() == buffer.data());
			CHECK(message->size() > *request_size);

			const auto response = parse_as<Protocol>(*message, copy);
			CHECK(response.type() == success_type);
			CHECK(response.transaction_id() == TestType::transaction_id);
			CHECK(response.read(required_text) == long_text);
		}

		SECTION("error")
		{
			const auto message = std::move(request)
				.to_response(typename echo::failure{.required_text = "e"})
				.finish()
			;
			REQUIRE(message);

			const auto response = parse_as<Protocol>(*message, copy);
			CHECK(response.type() == failure_type);
			CHECK(response.transaction_id() == TestType::transaction_id);
			CHECK(response.read(required_text) == "e");
		}

		SECTION("content without fields")
		{
			const auto message = std::move(request).to_response(typename ping::success{}).finish();
			REQUIRE(message);
			CHECK(message->size() == turner::__wire::attributes_offset<Protocol>);

			const auto response = parse_as<Protocol>(*message, copy);
			CHECK(response.type() == success_type);
			CHECK(std::ranges::empty(response.wire_attributes()));
		}

		SECTION("standalone content")
		{
			const auto message = std::move(request)
				.template to_response<turner::message_class::failure>(standalone{.required_text = "e"})
				.finish()
			;
			REQUIRE(message);

			const auto response = parse_as<Protocol>(*message, copy);
			CHECK(response.type() == failure_type);
			CHECK(response.read(required_text) == "e");
		}

		SECTION("mixed with single attribute")
		{
			const auto message = std::move(request)
				.to_response(typename echo::success{.required_text = "s"})
				.write(optional_text, "o")
				.finish()
			;
			REQUIRE(message);

			const auto response = parse_as<Protocol>(*message, copy);
			CHECK(response.read(required_text) == "s");
			CHECK(response.read(optional_text) == "o");
		}

		SECTION("integrity")
		{
			auto key = turner_test::sha1_key<Protocol>();
			const auto message = std::move(request)
				.to_response(typename echo::success{.required_text = "s"})
				.finish(key)
			;
			REQUIRE(message);

			const auto response = parse_as<Protocol>(*message, copy);
			CHECK(response.verify(key).has_value());
		}

		SECTION("target: separate buffer")
		{
			const auto original = buffer;
			auto target = make_buffer();
			const auto message = std::move(request)
				.to_response(target, typename echo::success{.required_text = "s"})
				.finish()
			;
			REQUIRE(message);
			CHECK(message->data() == target.data());
			CHECK(buffer == original);

			auto in_place = original;
			const auto expected = parse<Protocol>(in_place)
				.to_response(typename echo::success{.required_text = "s"})
				.finish()
			;
			CHECK(turner_test::hex(message) == turner_test::hex(expected));
		}

		SECTION("target: buffer of the message")
		{
			const auto message = std::move(request)
				.to_response(buffer, typename echo::success{.required_text = long_text})
				.finish()
			;
			REQUIRE(message);
			CHECK(message->data() == buffer.data());

			const auto response = parse_as<Protocol>(*message, copy);
			CHECK(response.type() == success_type);
			CHECK(response.transaction_id() == TestType::transaction_id);
			CHECK(response.read(required_text) == long_text);
		}

		SECTION("target: standalone content")
		{
			auto target = make_buffer();
			const auto message = std::move(request)
				.template to_response<turner::message_class::failure>(
					target,
					standalone{.required_text = "e"}
				)
				.finish()
			;
			REQUIRE(message);

			const auto response = parse_as<Protocol>(*message, copy);
			CHECK(response.type() == failure_type);
			CHECK(response.transaction_id() == TestType::transaction_id);
			CHECK(response.read(required_text) == "e");
		}

		SECTION("target: header does not fit")
		{
			auto target = turner_test::make_array<turner::__wire::attributes_offset<Protocol> - 1>();
			const auto message = std::move(request)
				.to_response(target, typename ping::success{})
				.finish()
			;
			CHECK(message == failed(turner::errc::buffer_too_small));
		}

		SECTION("message size limit")
		{
			auto large = make_buffer(Protocol::header_size + 0xffff + 1024);
			REQUIRE(writer_type{large, TestType::transaction_id, TestType::message_type}.finish());
			auto large_request = parse<Protocol>(large);

			auto response = std::move(large_request)
				.to_response(typename echo::success{.required_text = "s"})
			;
			const std::string value(decltype(attribute)::value_type::max_size, 'v');
			const auto count = 0x10000 / (value.size() + turner::__wire::attribute_header_size) + 1;
			for (size_t i = 0; i < count; ++i)
			{
				response.write(attribute, value);
			}
			CHECK(std::move(response).finish() == failed(turner::errc::buffer_too_small));
		}
	}
}

TEST_CASE("reader/protocol specific")
{
	namespace integrity = turner_test::integrity_message;

	SECTION("parse: type differs in high bits")
	{
		const auto high_byte = GENERATE(0x10, 0x20, 0x3f);
		CAPTURE(high_byte);
		auto buffer = buffer_of(turner_test::turn_message::allocate_request);
		buffer[0] = static_cast<std::byte>(high_byte);
		const auto message = turner::turn::parse(buffer, buffer.size());
		REQUIRE(message);
		CHECK(message->type() == ((high_byte << 8) | 0x03));
	}

	SECTION("parse: msturn message with unaligned attributes as stun")
	{
		auto buffer = buffer_of(turner_test::msturn_message::allocate_request);
		const auto message = turner::stun::parse(buffer, buffer.size());
		REQUIRE_FALSE(message);
		CHECK(message.error() == turner::errc::unexpected_message_length);
	}

	SECTION("parse: msturn message with aligned attributes as stun")
	{
		const auto &bytes = turner_test::msturn_message::set_active_destination_request;
		auto buffer = buffer_of(bytes);
		const auto message = turner::stun::parse(buffer, buffer.size());
		REQUIRE(message);
		CHECK(message->size() == bytes.size());
	}

	SECTION("parse: stun message as msturn")
	{
		auto buffer = buffer_of(turner_test::rfc5769::request);
		const auto message = turner::msturn::parse(buffer, buffer.size());
		REQUIRE_FALSE(message);
		CHECK(message.error() == turner::errc::invalid_magic_cookie);
	}

	SECTION("integrity: stun sha1 followed by sha256")
	{
		auto buffer = buffer_of(integrity::stun_sha1_sha256);
		const auto message = turner::stun::parse(buffer, buffer.size());
		REQUIRE(message);

		auto sha1 = turner_test::sha1_key<turner::stun>();
		auto sha256 = turner_test::sha256_key<turner::stun>();
		CHECK(message->integrity() == turner::integrity_algorithm::sha256);
		CHECK(message->verify(sha1).has_value());
		CHECK(message->verify(sha256).has_value());
		CHECK(std::ranges::distance(message->wire_attributes()) == 1);
	}

	SECTION("integrity: stun sha256 followed by sha1")
	{
		static constexpr auto bytes = turner_test::bytes(
			"00010044" "2112a442" "01020304" "05060708" "090a0b0c"
			"001c0020" "00000000" "00000000" "00000000" "00000000"
			"00000000" "00000000" "00000000" "00000000"
			"00080014" "00000000" "00000000" "00000000" "00000000" "00000000"
			"00060004" "75736572"
		);
		auto buffer = buffer_of(bytes);
		const auto message = turner::stun::parse(buffer, buffer.size());
		REQUIRE(message);

		auto sha1 = turner_test::sha1_key<turner::stun>();
		CHECK(message->integrity() == turner::integrity_algorithm::sha256);
		CHECK(message->verify(sha1) == failed(turner::errc::integrity_missing));
		CHECK(std::ranges::distance(message->wire_attributes()) == 0);
	}

	SECTION("integrity: stun attribute after integrity is ignored")
	{
		auto buffer = buffer_of(integrity::stun_sha1_software);
		const auto message = turner::stun::parse(buffer, buffer.size());
		REQUIRE(message);

		auto key = turner_test::sha1_key<turner::stun>();
		CHECK(message->integrity() == turner::integrity_algorithm::sha1);
		CHECK(message->verify(key).has_value());
		CHECK(message->read(turner::stun::username) == "user");
		CHECK(message->read(turner::stun::software) == failed(turner::errc::attribute_not_found));
	}

	SECTION("integrity: stun first of several is used")
	{
		auto buffer = buffer_of(integrity::stun_sha1_twice);
		const auto message = turner::stun::parse(buffer, buffer.size());
		REQUIRE(message);

		auto key = turner_test::sha1_key<turner::stun>();
		CHECK(message->integrity() == turner::integrity_algorithm::sha1);
		CHECK(message->verify(key).has_value());
		CHECK(std::ranges::distance(message->wire_attributes()) == 1);
	}

	SECTION("integrity: stun sha256 with bad length after other attribute is ignored")
	{
		static constexpr auto bytes = turner_test::bytes(
			"00010038" "2112a442" "01020304" "05060708" "090a0b0c"
			"00080014" "00000000" "00000000" "00000000" "00000000" "00000000"
			"80220004" "74657374"
			"001c0014" "00000000" "00000000" "00000000" "00000000" "00000000"
		);
		auto buffer = buffer_of(bytes);
		const auto message = turner::stun::parse(buffer, buffer.size());
		REQUIRE(message);
		CHECK(message->integrity() == turner::integrity_algorithm::sha1);
	}

	SECTION("integrity: stun fingerprint")
	{
		auto buffer = buffer_of(integrity::stun_sha1_fingerprint);
		const auto message = turner::stun::parse(buffer, buffer.size());
		REQUIRE(message);

		auto key = turner_test::sha1_key<turner::stun>();
		CHECK(message->integrity() == turner::integrity_algorithm::sha1);
		CHECK(message->verify(key).has_value());
		CHECK(std::ranges::distance(message->wire_attributes()) == 1);
	}

	SECTION("integrity: stun sha256 and fingerprint")
	{
		auto buffer = buffer_of(integrity::stun_sha256_fingerprint);
		const auto message = turner::stun::parse(buffer, buffer.size());
		REQUIRE(message);

		auto key = turner_test::sha256_key<turner::stun>();
		CHECK(message->integrity() == turner::integrity_algorithm::sha256);
		CHECK(message->verify(key).has_value());
		CHECK(std::ranges::distance(message->wire_attributes()) == 1);
	}

	SECTION("integrity: stun fingerprint only")
	{
		auto buffer = buffer_of(turner_test::stun_message::binding_request_software_fingerprint);
		const auto message = turner::stun::parse(buffer, buffer.size());
		REQUIRE(message);

		auto key = turner_test::sha1_key<turner::stun>();
		CHECK(message->integrity() == turner::integrity_algorithm::none);
		CHECK(message->verify(key) == failed(turner::errc::integrity_missing));
		CHECK(std::ranges::distance(message->wire_attributes()) == 1);
	}

	SECTION("integrity: msturn hmac input padding")
	{
		const auto bytes = GENERATE(
			std::span<const std::byte>{integrity::msturn_covers_64},
			std::span<const std::byte>{integrity::msturn_covers_65}
		);
		auto buffer = buffer_of(bytes);
		const auto message = turner::msturn::parse(buffer, buffer.size());
		REQUIRE(message);

		auto key = turner_test::sha1_key<turner::msturn>();
		CHECK(message->integrity() == turner::integrity_algorithm::sha1);
		CHECK(message->verify(key).has_value());
	}

	SECTION("parse: msturn 0x8028 is plain attribute")
	{
		auto buffer = buffer_of(turner_test::msturn_message::set_active_destination_request_0x8028);
		const auto message = turner::msturn::parse(buffer, buffer.size());
		REQUIRE(message);
		const auto attributes = message->wire_attributes();
		REQUIRE(std::ranges::distance(attributes) == 1);
		CHECK((*attributes.begin()).type == 0x8028);
	}

	SECTION("content: turn flag")
	{
		struct allocate
		{
			turner::required<turner::turn::requested_transport> requested_transport;
			turner::flag<turner::turn::dont_fragment> dont_fragment{};
		};

		auto with_flag = buffer_of(turner_test::turn_message::allocate_request_dont_fragment);
		const auto present = parse<turner::turn>(with_flag).read<allocate>();
		REQUIRE(present);
		CHECK(present->requested_transport == turner::transport_protocol::udp);
		CHECK(present->dont_fragment);

		auto without_flag = buffer_of(turner_test::turn_message::allocate_request);
		const auto absent = parse<turner::turn>(without_flag).read<allocate>();
		REQUIRE(absent);
		CHECK_FALSE(absent->dont_fragment);
	}

	SECTION("content: turn required address")
	{
		struct create_permission
		{
			turner::required<turner::turn::xor_peer_address> xor_peer_address;
		};

		auto buffer = buffer_of(turner_test::turn_message::create_permission_request);
		const auto request = parse<turner::turn>(buffer).read<create_permission>();
		REQUIRE(request);
		CHECK(request->xor_peer_address == turner_test::peer_address);
	}
}

} // namespace
