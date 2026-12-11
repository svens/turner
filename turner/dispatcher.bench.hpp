#pragma once

/**
 * \file turner/dispatcher.bench.hpp
 * Dispatcher benchmark servers and cases
 * \internal
 */

#include <turner/bench.hpp>
#include <turner/msturn.hpp>
#include <turner/protocol_error.hpp>
#include <turner/stun.hpp>
#include <turner/test.hpp>
#include <turner/turn.hpp>
#include <turner/writer.hpp>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <system_error>
#include <vector>

namespace turner_bench::dispatcher_stun
{

using turner::stun;
using turner_test::stun_id;

class server
{
public:

	[[nodiscard]] static auto handle_binding () noexcept
	{
		return [](auto request) noexcept
		{
			return handled(*request, tag::binding);
		};
	}

	[[nodiscard]] static auto handle_binding_indication () noexcept
	{
		return [](auto indication) noexcept
		{
			return handled(*indication, tag::binding_indication);
		};
	}

	[[nodiscard]] static auto handle_binding_success () noexcept
	{
		return [](auto success) noexcept
		{
			return handled(*success, tag::binding_success);
		};
	}

	[[nodiscard]] static auto handle_unhandled_request () noexcept
	{
		return [](auto, std::error_code error) noexcept
		{
			return unhandled(error, tag::unregistered_request, tag::failed_request);
		};
	}

	[[nodiscard]] static auto handle_unhandled_other () noexcept
	{
		return [](const auto &, std::error_code error) noexcept
		{
			return unhandled(error, tag::unregistered_other, tag::failed_other);
		};
	}
};

struct binding
{
	static constexpr auto expected = tag::binding;

	static std::vector<std::byte> make ()
	{
		return message_of<stun>(stun_id, stun::binding::request{});
	}
};

struct binding_indication
{
	static constexpr auto expected = tag::binding_indication;

	static std::vector<std::byte> make ()
	{
		return message_of<stun>(stun_id, stun::binding::indication{});
	}
};

struct unregistered_request
{
	static constexpr auto expected = tag::unregistered_request;

	static std::vector<std::byte> make ()
	{
		return message_of<stun>(stun_id, uint16_t{0x0002});
	}
};

struct unregistered_other
{
	static constexpr auto expected = tag::unregistered_other;

	static std::vector<std::byte> make ()
	{
		return message_of<stun>(
			stun_id,
			stun::binding::failure{.error_code = turner::protocol_errc::bad_request}
		);
	}
};

struct read_failure
{
	static constexpr auto expected = tag::failed_other;

	static std::vector<std::byte> make ()
	{
		return message_of<stun>(stun_id, stun::binding::success::type);
	}
};

} // namespace turner_bench::dispatcher_stun

namespace turner_bench::dispatcher_turn
{

using namespace std::chrono_literals;
using turner::stun;
using turner::turn;
using turner_test::peer_address;
using turner_test::stun_id;

class server
{
public:

	[[nodiscard]] static auto handle_binding () noexcept
	{
		return [](auto request) noexcept
		{
			return handled(*request, tag::binding);
		};
	}

	[[nodiscard]] static auto handle_allocate () noexcept
	{
		return [](auto request) noexcept
		{
			return handled(*request, tag::allocate);
		};
	}

	[[nodiscard]] static auto handle_refresh () noexcept
	{
		return [](auto request) noexcept
		{
			return handled(*request, tag::refresh);
		};
	}

	[[nodiscard]] static auto handle_create_permission () noexcept
	{
		return [](auto request) noexcept
		{
			return handled(*request, tag::create_permission);
		};
	}

	[[nodiscard]] static auto handle_channel_bind () noexcept
	{
		return [](auto request) noexcept
		{
			return handled(*request, tag::channel_bind);
		};
	}

	[[nodiscard]] static auto handle_send_indication () noexcept
	{
		return [](auto indication) noexcept
		{
			return handled(*indication, tag::send_indication);
		};
	}

	[[nodiscard]] static auto handle_unhandled_request () noexcept
	{
		return [](auto, std::error_code error) noexcept
		{
			return unhandled(error, tag::unregistered_request, tag::failed_request);
		};
	}

	[[nodiscard]] static auto handle_unhandled_other () noexcept
	{
		return [](const auto &, std::error_code error) noexcept
		{
			return unhandled(error, tag::unregistered_other, tag::failed_other);
		};
	}
};

inline constexpr std::array<std::byte, payload_size> payload{};
inline constexpr stun::credentials credentials{.username = "user", .realm = "realm", .nonce = "nonce"};

struct binding
{
	static constexpr auto expected = tag::binding;

	static std::vector<std::byte> make ()
	{
		return message_of<turn>(stun_id, stun::binding::request{});
	}
};

struct refresh
{
	static constexpr auto expected = tag::refresh;

	static std::vector<std::byte> make ()
	{
		auto buffer = turner_test::make_buffer(2048);
		return written(
			turner::message_writer<turn>{buffer, stun_id, turn::refresh::request{.lifetime = 600s}}
				.write(credentials)
				.finish()
		);
	}
};

struct send_indication
{
	static constexpr auto expected = tag::send_indication;

	static std::vector<std::byte> make ()
	{
		return message_of<turn>(
			stun_id,
			turn::send_indication::indication{.xor_peer_address = peer_address, .data = payload}
		);
	}
};

struct unregistered_request
{
	static constexpr auto expected = tag::unregistered_request;

	static std::vector<std::byte> make ()
	{
		return message_of<turn>(stun_id, uint16_t{0x0007});
	}
};

struct unregistered_other
{
	static constexpr auto expected = tag::unregistered_other;

	static std::vector<std::byte> make ()
	{
		return message_of<turn>(
			stun_id,
			turn::allocate::success{
				.xor_relayed_address = {peer_address},
				.lifetime = 600s,
				.xor_mapped_address = peer_address,
			}
		);
	}
};

struct read_failure
{
	static constexpr auto expected = tag::failed_request;

	static std::vector<std::byte> make ()
	{
		return message_of<turn>(stun_id, turn::allocate::request::type);
	}
};

} // namespace turner_bench::dispatcher_turn

namespace turner_bench::dispatcher_msturn
{

using turner::msturn;
using turner_test::msturn_id;
using turner_test::peer_address;

class server
{
public:

	[[nodiscard]] static auto handle_allocate () noexcept
	{
		return [](auto request) noexcept
		{
			return handled(*request, tag::allocate);
		};
	}

	[[nodiscard]] static auto handle_send_request () noexcept
	{
		return [](auto request) noexcept
		{
			return handled(*request, tag::send_request);
		};
	}

	[[nodiscard]] static auto handle_set_active_destination () noexcept
	{
		return [](auto request) noexcept
		{
			return handled(*request, tag::set_active_destination);
		};
	}

	[[nodiscard]] static auto handle_data_indication () noexcept
	{
		return [](auto indication) noexcept
		{
			return handled(*indication, tag::data_indication);
		};
	}

	[[nodiscard]] static auto handle_unhandled_request () noexcept
	{
		return [](auto, std::error_code error) noexcept
		{
			return unhandled(error, tag::unregistered_request, tag::failed_request);
		};
	}

	[[nodiscard]] static auto handle_unhandled_other () noexcept
	{
		return [](const auto &, std::error_code error) noexcept
		{
			return unhandled(error, tag::unregistered_other, tag::failed_other);
		};
	}
};

inline constexpr std::array<std::byte, payload_size> payload{};

struct allocate
{
	static constexpr auto expected = tag::allocate;

	static std::vector<std::byte> make ()
	{
		return message_of<msturn>(
			msturn_id,
			msturn::allocate::request{.ms_version = msturn::protocol_version::v4}
		);
	}
};

struct send_request
{
	static constexpr auto expected = tag::send_request;

	static std::vector<std::byte> make ()
	{
		return message_of<msturn>(
			msturn_id,
			msturn::send_request::request{
				.destination_address = peer_address,
				.data = payload,
				.ms_version = msturn::protocol_version::v4,
			}
		);
	}
};

struct data_indication
{
	static constexpr auto expected = tag::data_indication;

	static std::vector<std::byte> make ()
	{
		return message_of<msturn>(
			msturn_id,
			msturn::data_indication::indication{.remote_address = peer_address, .data = payload}
		);
	}
};

struct unregistered_request
{
	static constexpr auto expected = tag::unregistered_request;

	static std::vector<std::byte> make ()
	{
		return message_of<msturn>(msturn_id, uint16_t{0x0001});
	}
};

struct unregistered_other
{
	static constexpr auto expected = tag::unregistered_other;

	static std::vector<std::byte> make ()
	{
		return message_of<msturn>(
			msturn_id,
			msturn::allocate::failure{.error_code = turner::protocol_errc::bad_request}
		);
	}
};

struct read_failure
{
	static constexpr auto expected = tag::failed_request;

	static std::vector<std::byte> make ()
	{
		return message_of<msturn>(msturn_id, msturn::send_request::request::type);
	}
};

} // namespace turner_bench::dispatcher_msturn
