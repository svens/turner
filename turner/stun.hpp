#pragma once

/**
 * \file turner/stun.hpp
 * STUN protocol
 */

#include <turner/__wire.hpp>
#include <turner/attribute.hpp>
#include <turner/error.hpp>
#include <turner/field.hpp>
#include <turner/integrity.hpp>
#include <turner/method.hpp>
#include <turner/reader.hpp>
#include <turner/value.hpp>
#include <pal/packed_struct.hpp>
#include <pal/result.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace turner
{

namespace __stun
{

[[nodiscard]] pal::result<uint16_t> parse (std::span<std::byte> buffer, size_t received) noexcept;

struct password_algorithm
{
	pal::big_endian<uint16_t> algorithm;
	pal::big_endian<uint16_t> parameters_length;

	[[nodiscard]] static pal::result<uint16_t> read (std::span<const std::byte> bytes) noexcept
	{
		const auto &wire = pal::packed_as<password_algorithm>(bytes.first<sizeof(password_algorithm)>());
		if (wire.parameters_length.value() != 0)
		{
			return make_unexpected(errc::unexpected_attribute_value);
		}
		return wire.algorithm.value();
	}

	static void write (std::span<std::byte> bytes, uint16_t algorithm) noexcept
	{
		pal::packed_as<password_algorithm>(bytes.first<sizeof(password_algorithm)>()) =
		{
			.algorithm = algorithm,
			.parameters_length = 0,
		};
	}
};

static_assert(pal::packed_struct<password_algorithm>);

inline constexpr std::array<uint16_t, 4> class_bits{0x0000, 0x0010, 0x0100, 0x0110};

} // namespace __stun

/**
 * STUN protocol
 *
 * \see https://datatracker.ietf.org/doc/html/rfc8489
 */
struct stun
{
	/// Transaction ID
	using transaction_id = std::array<std::byte, 12>;

	/// Offset of transaction ID from beginning of message
	static constexpr size_t transaction_id_offset = 8;

	/// Message header size. Header length field does not count it.
	static constexpr size_t header_size = 20;

	/// Offset of \ref cookie from beginning of message
	static constexpr size_t cookie_offset = 4;

	/// Magic Cookie
	static constexpr auto cookie = __wire::bytes("2112a442");

	/// Attribute padding boundary
	static constexpr size_t attribute_alignment = 4;

	/// Largest method number
	static constexpr uint16_t max_method_number = 0x0fff;

	/// Return message type of method \a number in message class \a type: method bits interleaved with class bits
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-5
	[[nodiscard]] static constexpr uint16_t message_type (uint16_t number, message_class type) noexcept
	{
		return static_cast<uint16_t>(
			(number & 0x000f)
			| ((number & 0x0070) << 1)
			| ((number & 0x0f80) << 2)
			| __stun::class_bits[std::to_underlying(type)]
		);
	}

	/// Return method number of message type \a type: inverse of message_type() for method bits, class bits dropped
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-5
	[[nodiscard]] static constexpr uint16_t method_number (uint16_t type) noexcept
	{
		return static_cast<uint16_t>(
			(type & 0x000f)
			| ((type & 0x00e0) >> 1)
			| ((type & 0x3e00) >> 2)
		);
	}

	/// Password algorithm number
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-18.5
	enum class password_algorithm_id: uint16_t
	{
		md5 = 1, ///< MD5
		sha256 = 2, ///< SHA-256
	};

	/// Password algorithm with its parameters length, which is zero for every known algorithm. Only known
	/// algorithms with zero parameters length are read successfully.
	struct password_algorithm_value
	{
		/// Native value type
		using native_type = password_algorithm_id;

		/// Minimum value size on wire
		static constexpr size_t min_size = sizeof(__stun::password_algorithm);

		/// Maximum value size on wire
		static constexpr size_t max_size = sizeof(__stun::password_algorithm);

		/// Return size of \a native on wire
		[[nodiscard]] static size_t size (const native_type &) noexcept
		{
			return max_size;
		}

		/// Read native value from \a value
		[[nodiscard]] static pal::result<native_type> read (
			std::span<const std::byte>,
			std::span<const std::byte> value) noexcept
		{
			return __stun::password_algorithm::read(value).and_then(
				[](uint16_t number) noexcept -> pal::result<native_type>
				{
					const auto algorithm = static_cast<native_type>(number);
					if (algorithm == native_type::md5 || algorithm == native_type::sha256)
					{
						return algorithm;
					}
					return make_unexpected(errc::unexpected_attribute_value);
				}
			);
		}

		/// Write \a native into \a value
		static void write (
			std::span<const std::byte>,
			std::span<std::byte> value,
			const native_type &native) noexcept
		{
			__stun::password_algorithm::write(value, std::to_underlying(native));
		}
	};

	struct password_algorithms_value;

	/// PASSWORD-ALGORITHMS attribute native value: password algorithms in order of preference, at most
	/// \ref capacity of them. Algorithms not listed in \ref password_algorithm_id are kept.
	class password_algorithm_list
	{
	public:

		/// Maximum number of password algorithms
		static constexpr size_t capacity = 4;

		/// Iterator over password algorithms
		using const_iterator = std::array<password_algorithm_id, capacity>::const_iterator;

		/// Construct with \a algorithms, at most \ref capacity of them
		template <size_t N>
			requires(N <= capacity)
		constexpr password_algorithm_list (const password_algorithm_id (&algorithms)[N]) noexcept
		{
			for (const auto algorithm: algorithms)
			{
				push_back(algorithm);
			}
		}

		/// Return number of password algorithms
		[[nodiscard]] constexpr size_t size () const noexcept
		{
			return size_;
		}

		/// Return iterator to first password algorithm
		[[nodiscard]] constexpr const_iterator begin () const noexcept
		{
			return algorithms_.cbegin();
		}

		/// Return iterator past last password algorithm
		[[nodiscard]] constexpr const_iterator end () const noexcept
		{
			return algorithms_.cbegin() + static_cast<std::ptrdiff_t>(size_);
		}

		/// Return true if \a a and \a b have same password algorithms in same order
		friend constexpr bool operator== (
			const password_algorithm_list &a,
			const password_algorithm_list &b
		) noexcept = default;

	private:

		std::array<password_algorithm_id, capacity> algorithms_{};
		size_t size_ = 0;

		constexpr password_algorithm_list () noexcept = default;

		constexpr void push_back (password_algorithm_id algorithm) noexcept
		{
			algorithms_[size_++] = algorithm;
		}

		friend struct password_algorithms_value;
	};

	/// Password algorithms, each with its parameters length. Only lists of at most
	/// password_algorithm_list::capacity algorithms, each with zero parameters length, are read successfully.
	struct password_algorithms_value
	{
		/// Native value type
		using native_type = password_algorithm_list;

		/// Minimum value size on wire
		static constexpr size_t min_size = sizeof(__stun::password_algorithm);

		/// Maximum value size on wire
		static constexpr size_t max_size = password_algorithm_list::capacity * sizeof(__stun::password_algorithm);

		/// Return size of \a native on wire
		[[nodiscard]] static size_t size (const native_type &native) noexcept
		{
			return native.size() * sizeof(__stun::password_algorithm);
		}

		/// Read native value from \a value
		[[nodiscard]] static pal::result<native_type> read (
			std::span<const std::byte>,
			std::span<const std::byte> value) noexcept
		{
			constexpr auto algorithm_size = sizeof(__stun::password_algorithm);
			if (value.size() % algorithm_size != 0)
			{
				return make_unexpected(errc::unexpected_attribute_length);
			}

			native_type native;
			for (auto rest = value; !rest.empty(); rest = rest.subspan(algorithm_size))
			{
				const auto number = __stun::password_algorithm::read(rest);
				if (!number)
				{
					return pal::unexpected{number.error()};
				}
				native.push_back(static_cast<password_algorithm_id>(*number));
			}
			return native;
		}

		/// Write \a native into \a value
		static void write (
			std::span<const std::byte>,
			std::span<std::byte> value,
			const native_type &native) noexcept
		{
			constexpr auto algorithm_size = sizeof(__stun::password_algorithm);
			auto rest = value;
			for (const auto algorithm: native)
			{
				__stun::password_algorithm::write(rest, std::to_underlying(algorithm));
				rest = rest.subspan(algorithm_size);
			}
		}
	};

	/// MAPPED-ADDRESS
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.1
	static constexpr auto mapped_address = attribute<stun, endpoint_value, 0x0001>;

	/// USERNAME
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.3
	static constexpr auto username = attribute<stun, string_value<508>, 0x0006>;

	/// ERROR-CODE
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.8
	static constexpr auto error_code = attribute<stun, error_code_value<>, 0x0009>;

	/// UNKNOWN-ATTRIBUTES
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.13
	static constexpr auto unknown_attributes = attribute<stun, unknown_attributes_value, 0x000a>;

	/// REALM
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.9
	static constexpr auto realm = attribute<stun, string_value<763>, 0x0014>;

	/// NONCE
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.10
	static constexpr auto nonce = attribute<stun, string_value<763>, 0x0015>;

	/// PASSWORD-ALGORITHM
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.12
	static constexpr auto password_algorithm = attribute<stun, password_algorithm_value, 0x001d>;

	/// USERHASH
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.4
	static constexpr auto userhash = attribute<stun, bytes_value<32>, 0x001e>;

	/// XOR-MAPPED-ADDRESS
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.2
	static constexpr auto xor_mapped_address = attribute<stun, xor_endpoint_value, 0x0020>;

	/// PASSWORD-ALGORITHMS
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.11
	static constexpr auto password_algorithms = attribute<stun, password_algorithms_value, 0x8002>;

	/// ALTERNATE-DOMAIN
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.16
	static constexpr auto alternate_domain = attribute<stun, string_value<255>, 0x8003>;

	/// SOFTWARE
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.14
	static constexpr auto software = attribute<stun, string_value<763>, 0x8022>;

	/// ALTERNATE-SERVER
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.15
	static constexpr auto alternate_server = attribute<stun, endpoint_value, 0x8023>;

	struct binding;
	struct credentials;
	struct challenge;
	struct error;
	struct error_details;

	/// Type of \ref fingerprint
	class fingerprint_type
	{
		static constexpr size_t size = 8;

		static void write (std::span<std::byte, size> attribute, std::span<const std::byte> covered) noexcept;

		template <typename>
		friend class message_writer;
	};

	/// FINGERPRINT: pass to message_writer::finish() to append it as last attribute
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-14.7
	static constexpr fingerprint_type fingerprint{};

	/// Wire format of MESSAGE-INTEGRITY and MESSAGE-INTEGRITY-SHA256, used by message reader and writer
	class integrity_type
	{
		[[nodiscard]] static integrity_algorithm algorithm (
			std::span<const std::byte> message,
			size_t attributes_end
		) noexcept;

		[[nodiscard]] static pal::result<void> verify (
			__integrity::hmac &key,
			std::span<const std::byte> message,
			size_t attributes_end
		) noexcept;

		static void write (
			__integrity::hmac &key,
			std::span<std::byte> message,
			size_t attribute_offset
		) noexcept;

		template <typename>
		friend class message_reader;

		template <typename>
		friend class message_writer;
	};

	/// Key of MESSAGE-INTEGRITY and MESSAGE-INTEGRITY-SHA256, usable also with \ref turn messages
	using integrity_key = turner::integrity_key<stun>;

	/// Create HMAC-SHA1 key of long-term \a credentials: MD5(username ":" realm ":" password). Nonce is not used.
	/// For other combinations of password algorithm and HMAC, use integrity_key::sha1() and
	/// integrity_key::sha256().
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-9.2.2
	[[nodiscard]] static pal::result<integrity_key> sha1_key (const integrity_credentials &credentials) noexcept;

	/// Create HMAC-SHA256 key of long-term \a credentials: SHA-256(username ":" realm ":" password). Nonce is not
	/// used.
	/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-9.2.2
	[[nodiscard]] static pal::result<integrity_key> sha256_key (const integrity_credentials &credentials) noexcept;

	/// Validate message in first \a received bytes of \a buffer. \a buffer is whole I/O buffer: response to the
	/// message is built in it. \a received must not exceed \a buffer size.
	///
	/// Checks message structure (header, attribute layout), length of integrity attributes that
	/// message_reader::integrity() considers, and FINGERPRINT when present, not whether message type or
	/// attributes are known. Fails with errc::incomplete if \a received bytes do not hold whole message. Bytes
	/// following the message are ignored: use message_reader::size() to find them.
	[[nodiscard]] static pal::result<message_reader<stun>> parse (
		std::span<std::byte> buffer,
		size_t received
	) noexcept;
};

/**
 * Binding
 * \see https://datatracker.ietf.org/doc/html/rfc8489#section-3
 */
struct stun::binding: method<stun, 0x001, binding>
{
	/// Binding request
	struct request: request_type
	{
	};

	/// Binding success response
	struct success: success_type
	{
		/// XOR-MAPPED-ADDRESS
		required<stun::xor_mapped_address> xor_mapped_address;

		/// MAPPED-ADDRESS
		optional<stun::mapped_address> mapped_address{};
	};

	/// Binding error response
	struct failure: failure_type
	{
		/// ERROR-CODE
		required<stun::error_code> error_code;
	};

	/// Binding indication
	struct indication: indication_type
	{
	};
};

/// Long-term credential attributes of request, each optional
/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-9.2
struct stun::credentials
{
	/// USERNAME
	optional<stun::username> username{};

	/// REALM
	optional<stun::realm> realm{};

	/// NONCE
	optional<stun::nonce> nonce{};
};

/// Long-term credential challenge attributes of error response with error code 401 or 438
/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-9.2.4
struct stun::challenge
{
	/// REALM
	required<stun::realm> realm;

	/// NONCE
	required<stun::nonce> nonce;
};

/// Error code of error response without method failure content
/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-6.3.4
struct stun::error
{
	/// ERROR-CODE
	required<stun::error_code> error_code;
};

/// Optional attributes of error response, by error code
/// \see https://datatracker.ietf.org/doc/html/rfc8489#section-6.3.4
struct stun::error_details
{
	/// UNKNOWN-ATTRIBUTES, with error code 420
	optional<stun::unknown_attributes> unknown_attributes{};

	/// ALTERNATE-SERVER, with error code 300
	optional<stun::alternate_server> alternate_server{};

	/// ALTERNATE-DOMAIN, with error code 300
	optional<stun::alternate_domain> alternate_domain{};
};

} // namespace turner
