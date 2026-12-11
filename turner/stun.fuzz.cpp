#include <turner/fuzz.hpp>
#include <turner/integrity.hpp>
#include <turner/reader.hpp>
#include <turner/stun.hpp>
#include <pal/crypto/hash.hpp>
#include <pal/fuzz.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <tuple>
#include <string_view>

namespace
{

using turner::stun;
using turner_fuzz::require;
using turner_fuzz::valid;

constexpr size_t max_input = stun::header_size + 0xffff;

struct keys_type
{
	stun::integrity_key sha1;
	stun::integrity_key sha256;
	stun::integrity_key md5_key_sha256;
	stun::integrity_key empty_realm;
	stun::integrity_key rfc5769_short_term;
	stun::integrity_key rfc5769_long_term;
};

const turner::integrity_credentials credentials
{
	.username = "user",
	.realm = "realm",
	.nonce = "",
	.password = "pass",
};

pal::crypto::md5_hash::digest_type md5_key ()
{
	const auto digest = pal::crypto::md5_hash::one_shot(std::string_view{"user:realm:pass"});
	require(digest.has_value());
	return *digest;
}

keys_type &keys ()
{
	static keys_type keys
	{
		.sha1 = valid(stun::sha1_key(credentials)),
		.sha256 = valid(stun::sha256_key(credentials)),
		.md5_key_sha256 = valid(stun::integrity_key::sha256(md5_key())),
		.empty_realm = valid(stun::sha1_key({
			.username = "user",
			.realm = "",
			.nonce = "",
			.password = "pass",
		})),
		.rfc5769_short_term = valid(stun::integrity_key::sha1("VOkJxbRl1RmTxUk/WvJxBt")),
		.rfc5769_long_term = valid(stun::sha1_key({
			.username = "\xe3\x83\x9e\xe3\x83\x88\xe3\x83\xaa\xe3\x83\x83\xe3\x82\xaf\xe3\x82\xb9",
			.realm = "example.org",
			.nonce = "",
			.password = "TheMatrIX",
		})),
	};
	return keys;
}

void read_message (
	const turner::message_reader<stun> &parsed,
	std::span<const std::byte> message)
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
		stun::alternate_server
	>(parsed, message);
	turner_fuzz::check_contents<
		stun::binding::request,
		stun::binding::success,
		stun::binding::failure,
		stun::binding::indication,
		stun::credentials,
		stun::challenge,
		stun::error_details
	>(parsed, message);
	turner_fuzz::check_dispatch<
		stun::binding::request,
		stun::binding::success,
		stun::binding::failure,
		stun::binding::indication
	>(parsed, message);
	turner_fuzz::check_unknown<stun::binding::request, stun::credentials>(parsed);
	turner_fuzz::check_unknown<stun::binding::failure, stun::challenge, stun::error_details>(parsed);
	turner_fuzz::check_unknown<stun::binding::success>(parsed);
	turner_fuzz::check_unknown<stun::binding::indication>(parsed);
	auto &k = keys();
	turner_fuzz::check_integrity(
		parsed,
		k.sha1,
		k.sha256,
		k.md5_key_sha256,
		k.empty_realm,
		k.rfc5769_short_term,
		k.rfc5769_long_term
	);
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

	turner_fuzz::byte_buffer buffer;
	const auto message = turner_fuzz::parse_twice<stun>(input, buffer);
	if (message.empty())
	{
		return 0;
	}

	const auto parsed = stun::parse(buffer, size);
	require(parsed.has_value());
	read_message(*parsed, message);
	require(turner_fuzz::same_bytes(buffer, input));
	return 0;
}
