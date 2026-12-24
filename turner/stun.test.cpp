#include <turner/test.hpp>
#include <turner/stun.hpp>
#include <turner/method.hpp>
#include <turner/protocol_error.hpp>
#include <turner/turn.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <array>
#include <concepts>
#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

namespace
{

using turner::stun;
using turner_test::buffer_of;
using turner_test::hex;
using turner_test::make_buffer;
using turner_test::parse;
using turner_test::parse_as;
using turner_test::stun_id;

static_assert(sizeof(stun::transaction_id) == 12);
static_assert(stun::transaction_id_offset == 8);
static_assert(stun::header_size == 20);
static_assert(stun::cookie_offset == 4);
static_assert(stun::cookie == std::array{std::byte{0x21}, std::byte{0x12}, std::byte{0xa4}, std::byte{0x42}});
static_assert(stun::attribute_alignment == 4);
static_assert(stun::transaction_id_offset == stun::cookie_offset + stun::cookie.size());
static_assert(stun::header_size == stun::transaction_id_offset + sizeof(stun::transaction_id));

template <typename Protocol, typename Content>
concept readable = requires(const turner::message_reader<Protocol> &message)
{
	message.template read<Content>();
};

template <typename Protocol, typename Content>
concept usable = turner::message_content<Content> && readable<Protocol, Content>;

template <typename Protocol, typename Content>
concept startable = usable<Protocol, Content> && std::constructible_from<
	turner::message_writer<Protocol>,
	std::span<std::byte>,
	const typename Protocol::transaction_id &,
	const Content &
>;

template <typename Protocol, typename Content>
concept appendable = usable<Protocol, Content>
	&& requires(turner::message_writer<Protocol> &writer, const Content &content)
	{
		writer.write(content);
	};

static_assert(startable<stun, stun::binding::request>);
static_assert(startable<stun, stun::binding::success>);
static_assert(startable<stun, stun::binding::failure>);
static_assert(startable<stun, stun::binding::indication>);
static_assert(appendable<stun, stun::credentials>);
static_assert(appendable<stun, stun::challenge>);
static_assert(appendable<stun, stun::error>);
static_assert(appendable<stun, stun::error_details>);

static_assert(startable<turner::turn, stun::binding::request>);
static_assert(startable<turner::turn, stun::binding::success>);
static_assert(startable<turner::turn, stun::binding::failure>);
static_assert(startable<turner::turn, stun::binding::indication>);
static_assert(appendable<turner::turn, stun::credentials>);
static_assert(appendable<turner::turn, stun::challenge>);
static_assert(appendable<turner::turn, stun::error>);
static_assert(appendable<turner::turn, stun::error_details>);

static_assert(stun::binding::request::type == 0x0001);
static_assert(stun::binding::success::type == 0x0101);
static_assert(stun::binding::failure::type == 0x0111);
static_assert(stun::binding::indication::type == 0x0011);

template <typename Challenge>
concept challenge_without_realm_or_nonce = requires
{
	Challenge{};
} || requires
{
	Challenge{.realm = "realm"};
} || requires
{
	Challenge{.nonce = "nonce"};
};

static_assert(!challenge_without_realm_or_nonce<stun::challenge>);

template <typename... Content>
concept can_list_unknown = requires(const turner::message_reader<stun> &message)
{
	message.template unknown<Content...>();
};

struct turn_content
{
	turner::optional<turner::turn::lifetime> lifetime{};
};

static_assert(can_list_unknown<stun::binding::request, stun::credentials>);
static_assert(!can_list_unknown<>);
static_assert(!can_list_unknown<turn_content>);
static_assert(!can_list_unknown<stun::credentials, stun::credentials>);
static_assert(!can_list_unknown<stun::credentials, stun::challenge>);

TEST_CASE("stun")
{
	SECTION("binding: read success")
	{
		auto ipv4_buffer = buffer_of(turner_test::rfc5769::ipv4_response);
		const auto ipv4 = parse<stun>(ipv4_buffer).read<stun::binding::success>();
		REQUIRE(ipv4);
		CHECK(ipv4->xor_mapped_address == turner_test::peer_address);

		auto ipv6_buffer = buffer_of(turner_test::rfc5769::ipv6_response);
		const auto ipv6 = parse<stun>(ipv6_buffer).read<stun::binding::success>();
		REQUIRE(ipv6);
		CHECK(ipv6->xor_mapped_address == turner_test::rfc5769_ipv6_address);
	}

	SECTION("binding: read failure")
	{
		auto buffer = buffer_of(turner_test::stun_message::binding_error);
		const auto failure = parse<stun>(buffer).read<stun::binding::failure>();
		REQUIRE(failure);
		CHECK(failure->error_code == turner::protocol_errc::unauthorized);
		CHECK(failure->error_code->reason == "Unauthorized");

		const auto details = parse<stun>(buffer).read<stun::error_details>();
		REQUIRE(details);
		CHECK_FALSE(details->unknown_attributes);
		CHECK_FALSE(details->alternate_server);
		CHECK_FALSE(details->alternate_domain);
	}

	SECTION("binding: write indication")
	{
		auto buffer = make_buffer();
		const auto message = turner::message_writer<stun>{buffer, stun_id, stun::binding::indication{}}
			.finish()
		;
		CHECK(hex(message) == hex(turner_test::stun_message::binding_indication));
	}

	SECTION("binding: write failure")
	{
		auto buffer = make_buffer();
		const auto message = turner::message_writer<stun>
		{
			buffer,
			stun_id,
			stun::binding::failure{.error_code = turner::protocol_errc::unauthorized}
		}
		.finish();
		CHECK(hex(message) == hex(turner_test::stun_message::binding_error));
	}

	SECTION("binding: failure with details round trip")
	{
		auto buffer = make_buffer();
		const auto message = turner::message_writer<stun>
		{
			buffer,
			stun_id,
			stun::binding::failure{.error_code = turner::protocol_errc::try_alternate}
		}
		.write(stun::error_details
		{
			.unknown_attributes = turner::attribute_type_list{{0x0024}},
			.alternate_server = turner_test::server_address,
			.alternate_domain = "example.org",
		})
		.finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		const auto response = parse_as<stun>(*message, copy);
		const auto failure = response.read<stun::binding::failure>();
		REQUIRE(failure);
		CHECK(failure->error_code == turner::protocol_errc::try_alternate);
		const auto details = response.read<stun::error_details>();
		REQUIRE(details);
		CHECK(details->unknown_attributes == turner::attribute_type_list{{0x0024}});
		CHECK(details->alternate_server == turner_test::server_address);
		CHECK(details->alternate_domain == std::string_view{"example.org"});
	}

	SECTION("binding: success round trip")
	{
		const auto address = GENERATE(turner_test::peer_address, turner_test::rfc5769_ipv6_address);
		auto buffer = make_buffer();
		const auto message = turner::message_writer<stun>
		{
			buffer,
			stun_id,
			stun::binding::success{.xor_mapped_address = address}
		}
		.finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		const auto success = parse_as<stun>(*message, copy).read<stun::binding::success>();
		REQUIRE(success);
		CHECK(success->xor_mapped_address == address);
	}

	SECTION("credentials: read")
	{
		auto buffer = buffer_of(turner_test::rfc5769::long_term_request);
		const auto credentials = parse<stun>(buffer).read<stun::credentials>();
		REQUIRE(credentials);
		REQUIRE(credentials->username);
		CHECK(*credentials->username
			==
			"\xe3\x83\x9e\xe3\x83\x88\xe3\x83\xaa\xe3\x83\x83\xe3\x82\xaf\xe3\x82\xb9"
		);
		REQUIRE(credentials->realm);
		CHECK(*credentials->realm == "example.org");
		REQUIRE(credentials->nonce);
		CHECK(*credentials->nonce == "f//499k954d6OL34oL9FSTvy64sA");
	}

	SECTION("challenge: respond and read")
	{
		auto buffer = make_buffer();
		REQUIRE(turner::message_writer<stun>{buffer, stun_id, stun::binding::request{}}.finish());

		const auto message = parse<stun>(buffer)
			.to_response(stun::binding::failure{.error_code = turner::protocol_errc::unauthorized})
			.write(stun::challenge{.realm = "example.org", .nonce = "nonce"})
			.finish()
		;
		REQUIRE(message);

		std::vector<std::byte> copy;
		const auto response = parse_as<stun>(*message, copy);
		CHECK(response.type() == stun::binding::failure::type);
		CHECK(response.transaction_id() == stun_id);

		const auto failure = response.read<stun::binding::failure>();
		REQUIRE(failure);
		CHECK(failure->error_code == turner::protocol_errc::unauthorized);

		const auto challenge = response.read<stun::challenge>();
		REQUIRE(challenge);
		CHECK(challenge->realm == "example.org");
		CHECK(challenge->nonce == "nonce");
	}

	SECTION("challenge: absent")
	{
		auto buffer = buffer_of(turner_test::stun_message::binding_error);
		CHECK(parse<stun>(buffer).read<stun::challenge>()
			==
			turner_test::failed(turner::errc::attribute_not_found)
		);
	}

	SECTION("challenge: nonce missing")
	{
		auto buffer = make_buffer();
		const auto message = turner::message_writer<stun>
		{
			buffer,
			stun_id,
			stun::binding::failure{.error_code = turner::protocol_errc::unauthorized}
		}
		.write(stun::realm, "example.org")
		.finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		CHECK(parse_as<stun>(*message, copy).read<stun::challenge>()
			==
			turner_test::failed(turner::errc::attribute_not_found)
		);
	}

	SECTION("unknown: method and credentials")
	{
		auto buffer = buffer_of(turner_test::rfc5769::request);
		const auto request = parse<stun>(buffer);
		CHECK(request.unknown<stun::binding::request, stun::credentials>()
			==
			turner::attribute_type_list{{0x0024}}
		);
		CHECK(request.unknown<stun::binding::request>() == turner::attribute_type_list{{0x0024, 0x0006}});
	}
}

} // namespace
