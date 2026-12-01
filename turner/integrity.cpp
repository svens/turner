#include <turner/integrity.hpp>
#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <variant>

namespace turner::__integrity
{

void hmac::update (std::span<const std::byte> input) noexcept
{
	if (auto *sha1 = std::get_if<sha1_type>(&impl_))
	{
		sha1->update(input);
	}
	else
	{
		std::get_if<sha256_type>(&impl_)->update(input);
	}
}

void hmac::finish (std::span<std::byte> digest) noexcept
{
	if (auto *sha1 = std::get_if<sha1_type>(&impl_))
	{
		std::ranges::copy(sha1->finish(), digest.begin());
	}
	else
	{
		std::ranges::copy(std::get_if<sha256_type>(&impl_)->finish(), digest.begin());
	}
}

bool hmac::finish_matches (std::span<const std::byte> expected) noexcept
{
	std::array<std::byte, sha256_type::digest_size> digest{};
	finish(std::span{digest}.first(expected.size()));

	// timing must not reveal the first mismatching byte
	volatile std::byte difference{};
	for (size_t i = 0; i < expected.size(); ++i)
	{
		difference = difference | (digest[i] ^ expected[i]);
	}
	return difference == std::byte{};
}

} // namespace turner::__integrity
