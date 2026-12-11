#include <turner/fuzz.hpp>
#include <turner/error.hpp>
#include <turner/integrity.hpp>
#include <turner/reader.hpp>
#include <turner/session.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <pal/fuzz.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <tuple>

namespace
{

using turner::stun;
using turner::turn;
using turner_fuzz::inside;
using turner_fuzz::require;
using turner_fuzz::valid;

constexpr size_t max_input = turn::header_size + 0xffff;

struct keys_type
{
	turn::integrity_key sha1;
	turn::integrity_key sha256;
};

const turner::integrity_credentials credentials
{
	.username = "user",
	.realm = "realm",
	.nonce = "",
	.password = "pass",
};

keys_type &keys ()
{
	static keys_type keys
	{
		.sha1 = valid(turn::sha1_key(credentials)),
		.sha256 = valid(turn::sha256_key(credentials)),
	};
	return keys;
}

void read_turn_message (const turner::message_reader<turn> &parsed, std::span<const std::byte> message)
{
	turner_fuzz::read_attributes<
		stun::mapped_address,
		stun::username,
		stun::error_code,
		stun::unknown_attributes,
		stun::realm,
		stun::nonce,
		stun::password_algorithm,
		stun::userhash,
		stun::xor_mapped_address,
		stun::password_algorithms,
		stun::alternate_domain,
		stun::software,
		stun::alternate_server,
		turn::channel_number,
		turn::lifetime,
		turn::xor_peer_address,
		turn::data,
		turn::xor_relayed_address,
		turn::requested_address_family,
		turn::requested_transport,
		turn::dont_fragment,
		turn::additional_address_family,
		turn::address_error_code
	>(parsed, message);
	turner_fuzz::check_contents<
		stun::binding::request,
		stun::binding::success,
		stun::binding::failure,
		stun::binding::indication,
		stun::credentials,
		stun::challenge,
		stun::error_details,
		turn::allocate::request,
		turn::allocate::success,
		turn::allocate::failure,
		turn::refresh::request,
		turn::refresh::success,
		turn::refresh::failure,
		turn::send_indication::indication,
		turn::data_indication::indication,
		turn::create_permission::request,
		turn::create_permission::success,
		turn::create_permission::failure,
		turn::channel_bind::request,
		turn::channel_bind::success,
		turn::channel_bind::failure
	>(parsed, message);
	turner_fuzz::check_dispatch<
		stun::binding::request,
		stun::binding::success,
		stun::binding::failure,
		stun::binding::indication,
		turn::allocate::request,
		turn::allocate::success,
		turn::allocate::failure,
		turn::refresh::request,
		turn::refresh::success,
		turn::refresh::failure,
		turn::send_indication::indication,
		turn::data_indication::indication,
		turn::create_permission::request,
		turn::create_permission::success,
		turn::create_permission::failure,
		turn::channel_bind::request,
		turn::channel_bind::success,
		turn::channel_bind::failure
	>(parsed, message);
	turner_fuzz::check_unknown<turn::allocate::request, stun::credentials>(parsed);
	turner_fuzz::check_unknown<turn::allocate::success>(parsed);
	turner_fuzz::check_unknown<turn::allocate::failure, stun::challenge, stun::error_details>(parsed);
	turner_fuzz::check_unknown<turn::create_permission::request, stun::credentials>(parsed);
	turner_fuzz::check_unknown<turn::refresh::request, stun::credentials>(parsed);
	turner_fuzz::check_unknown<turn::channel_bind::request, stun::credentials>(parsed);
	turner_fuzz::check_unknown<turn::send_indication::indication>(parsed);
	turner_fuzz::check_unknown<turn::data_indication::indication>(parsed);
	turner_fuzz::check_unknown<turn::channel_bind::success>(parsed);
	turner_fuzz::check_integrity(parsed, keys().sha1, keys().sha256);
}

void check_messages (std::span<const std::byte> input)
{
	turner_fuzz::byte_buffer buffer;
	const auto message = turner_fuzz::parse_twice<turn>(input, buffer);
	if (message.empty())
	{
		return;
	}

	const auto parsed = turn::parse(buffer, input.size());
	require(parsed.has_value());
	read_turn_message(*parsed, message);
	require(turner_fuzz::same_bytes(buffer, input));
}

void check_channel_data (std::span<const std::byte> input)
{
	const auto buffer = turner_fuzz::copy_of(input);
	const auto datagram = turn::parse_channel_data(buffer, buffer.size(), turner::transport::datagram);
	const auto stream = turn::parse_channel_data(buffer, buffer.size(), turner::transport::stream);

	const auto tailed = turner_fuzz::copy_of(input, 16);
	for (const auto transport: {turner::transport::datagram, turner::transport::stream})
	{
		const auto exact = turn::parse_channel_data(buffer, buffer.size(), transport);
		const auto with_tail = turn::parse_channel_data(tailed, input.size(), transport);
		require(exact.has_value() == with_tail.has_value());
		if (exact)
		{
			require(exact->channel() == with_tail->channel());
			require(exact->size() == with_tail->size());
			require(exact->payload().size() == with_tail->payload().size());
		}
		else
		{
			require(exact.error() == with_tail.error());
		}
	}

	for (const auto *parsed: {&datagram, &stream})
	{
		if (*parsed)
		{
			const auto &frame = **parsed;
			require(frame.size() <= buffer.size());
			require(inside(frame.payload(), std::span{buffer}.first(frame.size())));
			turner_fuzz::touch(frame.payload());
		}
	}
	if (stream)
	{
		require(datagram.has_value());
		require(datagram->channel() == stream->channel());
		require(datagram->payload().data() == stream->payload().data());
		require(datagram->payload().size() == stream->payload().size());
	}

	if (input.size() >= 4)
	{
		const bool is_data = turn::peek(input) == turner::session_content::data;
		const bool channel_ok = datagram || !turner_fuzz::failed_with(
			datagram.error(),
			turner::errc::unexpected_message_type
		);
		require(is_data == channel_ok);
	}
}

} // namespace

extern "C" int LLVMFuzzerInitialize (int *argc, char ***argv)
{
	pal::fuzz::init(argc, argv, max_input);
	std::ignore = keys();
	return 0;
}

extern "C" int LLVMFuzzerTestOneInput (const uint8_t *data, std::size_t size)
{
	const std::span input{reinterpret_cast<const std::byte *>(data), size};
	check_messages(input);
	check_channel_data(input);
	return 0;
}
