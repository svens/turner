#include <turner/fuzz.hpp>
#include <turner/simple_client/simple_client.hpp>
#include <turner/reader.hpp>
#include <turner/stun.hpp>
#include <pal/fuzz.hpp>
#include <pal/result.hpp>
#include <cstddef>
#include <cstdint>
#include <span>

namespace
{

using turner::stun;
using turner_fuzz::require;

constexpr size_t max_input = stun::header_size + 0xffff;

template <typename Success, typename Protocol>
bool acceptable (const turner::message_reader<Protocol> &message, size_t received)
{
	return message.size() == received
		&& message.type() == Success::type
		&& !message.template unknown<Success>();
}

template <typename Success, typename Protocol>
void check_success (
	const typename Protocol::transaction_id &id,
	const pal::result<turner::message_reader<Protocol>> &message,
	std::span<std::byte> buffer,
	std::span<const std::byte> input)
{
	const turner::simple_client::simple_client<Protocol> client;
	const auto response = client.template expect<Success>(id, buffer);
	require(turner_fuzz::same_bytes(buffer, input));

	if (!message || !acceptable<Success>(*message, input.size()))
	{
		require(!response);
		return;
	}
	const auto content = message->template read<Success>();
	require(response.has_value() == content.has_value());
	if (response)
	{
		turner_fuzz::require_same_fields(*response, *content);
	}
	else
	{
		require(response.error() == content.error());
	}
}

template <typename Protocol, typename... Success>
void check_expect (std::span<const std::byte> input)
{
	auto buffer = turner_fuzz::copy_of(input);
	const auto message = Protocol::parse(buffer, buffer.size());
	const auto id = message ? message->transaction_id() : typename Protocol::transaction_id{};
	(check_success<Success, Protocol>(id, message, buffer, input), ...);
}

} // namespace

extern "C" int LLVMFuzzerInitialize (int *argc, char ***argv)
{
	pal::fuzz::init(argc, argv, max_input);
	return 0;
}

extern "C" int LLVMFuzzerTestOneInput (const uint8_t *data, std::size_t size)
{
	const std::span input{reinterpret_cast<const std::byte *>(data), size};
	check_expect<stun, stun::binding::success>(input);
	return 0;
}
