#include <app/server_e2e/trace.hpp>
#include <app/server_e2e/static_config.hpp>
#include <turner/stun.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <format>

namespace turner::app_server_e2e
{

namespace
{

constexpr std::size_t word_size = 4;
constexpr std::size_t words_per_line = 8;

std::uint16_t to_uint16 (std::span<const std::byte> bytes, std::size_t offset)
{
	return static_cast<std::uint16_t>(
		std::to_integer<unsigned>(bytes[offset]) << 8 | std::to_integer<unsigned>(bytes[offset + 1])
	);
}

bool is_stun (std::span<const std::byte> bytes)
{
	return bytes.size() >= stun::header_size
		&& (to_uint16(bytes, 0) & 0xc000) == 0
		&& std::ranges::equal(bytes.subspan(stun::cookie_offset, stun::cookie.size()), stun::cookie)
	;
}

std::string describe (std::span<const std::byte> bytes)
{
	auto size = std::format("{} byte{}", bytes.size(), bytes.size() == 1 ? "" : "s");
	if (!is_stun(bytes))
	{
		return size;
	}

	static constexpr std::array classes{"request", "indication", "response", "error response"};
	const auto type = to_uint16(bytes, 0);
	const auto method = stun::method_number(type);
	const auto message_class = (type & 0x0010) >> 4 | (type & 0x0100) >> 7;
	const auto message_size = stun::header_size + to_uint16(bytes, 2);
	return std::format(
		"{}{} {}{}, {}",
		message_size > bytes.size() ? "start of " : "",
		method == stun::binding::method_number ? "Binding" : std::format("method {:#05x}", method),
		classes.at(message_class),
		message_size < bytes.size() ? " and more" : "",
		size
	);
}

} // namespace

void trace::event (std::string_view what)
{
	if (!enabled_)
	{
		return;
	}
	const std::lock_guard lock{mutex_};
	const std::chrono::duration<double> time = std::chrono::steady_clock::now() - start_;
	text_ += std::format("\n  {:.3f}  {}", time.count(), what);
}

void trace::sent (std::span<const std::byte> bytes)
{
	message('>', bytes);
}

void trace::received (std::span<const std::byte> bytes)
{
	message('<', bytes);
}

void trace::message (char direction, std::span<const std::byte> bytes)
{
	if (!enabled_)
	{
		return;
	}
	std::string details;
	const auto shown = bytes.first((std::min)(bytes.size(), static_config::max_trace_size));
	const auto header_size = is_stun(bytes) ? stun::header_size : 0;
	for (std::size_t i = 0; i < shown.size(); ++i)
	{
		const auto is_line_start = i < header_size
			? i == 0
			: (i - header_size) % (words_per_line * word_size) == 0
		;
		if (is_line_start)
		{
			details += "\n         ";
		}
		else if (i % word_size == 0)
		{
			details += ' ';
		}
		details += std::format("{:02x}", std::to_integer<unsigned>(shown[i]));
	}
	if (shown.size() != bytes.size())
	{
		details += " ...";
	}
	event(std::format("{} {}{}", direction, describe(bytes), details));
}

} // namespace turner::app_server_e2e
