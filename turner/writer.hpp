#pragma once

/**
 * \file turner/writer.hpp
 * Message writer
 */

#include <turner/__wire.hpp>
#include <turner/attribute.hpp>
#include <turner/error.hpp>
#include <turner/field.hpp>
#include <turner/integrity.hpp>
#include <turner/method.hpp>
#include <pal/result.hpp>
#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>
#include <utility>

namespace turner
{

namespace __writer
{

template <typename Protocol>
void write_header (
	std::span<std::byte> message,
	uint16_t type,
	size_t length,
	const typename Protocol::transaction_id &transaction_id) noexcept
{
	__wire::type_and_length::write(message, type, length);
	std::ranges::copy(
		Protocol::cookie,
		message.subspan<Protocol::cookie_offset, Protocol::cookie.size()>().begin()
	);
	std::ranges::copy(
		transaction_id,
		message.subspan<Protocol::transaction_id_offset, sizeof(transaction_id)>().begin()
	);
}

template <typename Protocol, typename PeerAttribute, typename DataAttribute>
std::span<const std::byte> make_data_indication (
	std::span<std::byte> buffer,
	uint16_t type,
	const typename Protocol::transaction_id &id,
	const typename PeerAttribute::value_type::native_type &peer,
	std::span<const std::byte> payload) noexcept
{
	using peer_value = typename PeerAttribute::value_type;
	constexpr auto attributes_offset = __wire::attributes_offset<Protocol>;

	const auto peer_size = peer_value::size(peer);
	const auto prefix_size = attributes_offset
		+ __wire::attribute_header_size
		+ peer_size
		+ __wire::attribute_header_size
	;
	const auto padding = __wire::padding(payload.size(), Protocol::attribute_alignment);
	const auto message = __wire::frame_around(buffer, payload, prefix_size, padding);
	write_header<Protocol>(message, type, message.size() - Protocol::header_size, id);

	const auto attributes = message.subspan(attributes_offset);
	__wire::type_and_length::write(attributes, PeerAttribute::type, peer_size);
	peer_value::write(message, attributes.subspan(__wire::attribute_header_size, peer_size), peer);

	const auto data_attribute = attributes.subspan(__wire::attribute_header_size + peer_size);
	__wire::type_and_length::write(data_attribute, DataAttribute::type, payload.size());
	std::ranges::fill(message.last(padding), std::byte{});
	return message;
}

} // namespace __writer

template <typename Protocol>
class message_reader;

/// Writer of \a Protocol message into caller's buffer. After first failure, later writes do nothing and finish()
/// reports that failure. Attribute does not fit if it exceeds buffer or makes message longer than message length
/// field allows.
template <typename Protocol>
class message_writer
{
public:

	/// Protocol the message is written as
	using protocol_type = Protocol;

	/// Start writing message of \a type (as in message header, host byte order) with \a transaction_id into
	/// \a buffer. Fails with errc::buffer_too_small if message header (for MS-TURN, with Magic Cookie) does not
	/// fit.
	message_writer (
		std::span<std::byte> buffer,
		const typename Protocol::transaction_id &transaction_id,
		uint16_t type) noexcept
	{
		if (buffer.size() < size_)
		{
			error_ = errc::buffer_too_small;
			return;
		}
		buffer_ = buffer.first((std::min)(buffer.size(), max_message_size));
		__writer::write_header<Protocol>(buffer_, type, 0, transaction_id);
	}

	/// Start writing \a content's message with \a transaction_id into \a buffer, and append \a content.
	/// Values of \a content must not refer to bytes of the buffer.
	/// \see write(const Content &)
	template <message_content Content>
		requires __message_content::has_method_message<Content>
			&& __message_content::usable<Content, Protocol>
	message_writer (
		std::span<std::byte> buffer,
		const typename Protocol::transaction_id &transaction_id,
		const Content &content) noexcept
		: message_writer{buffer, transaction_id, __message_content::base_of<Content>::type}
	{
		write_fields(content);
	}

	/// Append attribute with \a value, which must not refer to bytes of the buffer. Not available for attribute
	/// without value (flag). Fails with:
	/// - errc::unexpected_attribute_length if size of \a value is outside bounds of attribute value type
	/// - errc::buffer_too_small if attribute does not fit
	template <typename Self, typename P, attribute_value V, uint16_t Type>
		requires usable_with<attribute_type<P, V, Type>, protocol_type>
			&& (!std::is_empty_v<typename V::native_type>)
			&& (!std::is_const_v<std::remove_reference_t<Self>>)
	Self &&write (this Self &&self, attribute_type<P, V, Type>, const typename V::native_type &value) noexcept
	{
		self.template append<V>(Type, value);
		return std::forward<Self>(self);
	}

	/// Append attribute without value (flag). Fails with errc::buffer_too_small if attribute does not fit.
	template <typename Self, typename P, attribute_value V, uint16_t Type>
		requires usable_with<attribute_type<P, V, Type>, protocol_type>
			&& std::is_empty_v<typename V::native_type>
			&& (!std::is_const_v<std::remove_reference_t<Self>>)
	Self &&write (this Self &&self, attribute_type<P, V, Type>) noexcept
	{
		self.template append<V>(Type, typename V::native_type{});
		return std::forward<Self>(self);
	}

	/// Append attributes of fields of \a content, in field declaration order:
	/// - required field always
	/// - optional field if it holds a value
	/// - flag field if set
	/// - repeated field once per value
	///
	/// Errors are same as for single-attribute write(). \a content has no method message base: method content is
	/// written by the constructor or message_reader::to_response().
	template <typename Self, message_content Content>
		requires (!__message_content::has_method_message<Content>)
			&& (__message_content::usable_fields<protocol_type>(__message_content::fields<Content>{}))
			&& (!std::is_const_v<std::remove_reference_t<Self>>)
	Self &&write (this Self &&self, const Content &content) noexcept
	{
		self.write_fields(content);
		return std::forward<Self>(self);
	}

	/// Return written message, or first failure
	[[nodiscard]] pal::result<std::span<const std::byte>> finish () && noexcept
	{
		return check_room(0).transform([this]() noexcept
		{
			return complete(size_);
		});
	}

	/// Append FINGERPRINT as last attribute and return written message, or first failure. Fails with
	/// errc::buffer_too_small if FINGERPRINT does not fit. Available only for protocols that define FINGERPRINT
	/// (stun::fingerprint).
	template <std::same_as<typename protocol_type::fingerprint_type> Fingerprint>
	[[nodiscard]] pal::result<std::span<const std::byte>> finish (Fingerprint) && noexcept
	{
		return check_room(Fingerprint::size).transform([this]() noexcept
		{
			return append_fingerprint<Fingerprint>();
		});
	}

	/// Append integrity attribute matching \a key as last attribute and return written message, or first
	/// failure. Fails with errc::buffer_too_small if attribute does not fit.
	template <typename P>
		requires std::derived_from<protocol_type, P>
	[[nodiscard]] pal::result<std::span<const std::byte>> finish (integrity_key<P> &key) && noexcept
	{
		const auto attribute_size = integrity_attribute_size(key.hmac_);
		return check_room(attribute_size).transform([&]() noexcept
		{
			return append_integrity(key.hmac_, attribute_size);
		});
	}

	/// As finish(integrity_key<P> &), followed by FINGERPRINT as last attribute. Available only for protocols
	/// that define FINGERPRINT (stun::fingerprint).
	template <typename P, std::same_as<typename protocol_type::fingerprint_type> Fingerprint>
		requires std::derived_from<protocol_type, P>
	[[nodiscard]] pal::result<std::span<const std::byte>> finish (integrity_key<P> &key, Fingerprint) && noexcept
	{
		const auto attribute_size = integrity_attribute_size(key.hmac_);
		return check_room(attribute_size + Fingerprint::size).transform([&]() noexcept
		{
			append_integrity(key.hmac_, attribute_size);
			return append_fingerprint<Fingerprint>();
		});
	}

private:

	static constexpr size_t max_message_size = protocol_type::header_size + 0xffff;

	std::span<std::byte> buffer_;
	size_t size_ = __wire::attributes_offset<protocol_type>;
	errc error_{};

	message_writer (std::span<std::byte> buffer, uint16_t type) noexcept
		: buffer_{buffer.first((std::min)(buffer.size(), max_message_size))}
	{
		__wire::type_and_length::write(buffer_, type, 0);
	}

	friend class message_reader<protocol_type>;

	[[nodiscard]] pal::result<void> check_room (size_t size) const noexcept
	{
		if (error_ != errc{})
		{
			return make_unexpected(error_);
		}
		if (size_ + size > buffer_.size())
		{
			return make_unexpected(errc::buffer_too_small);
		}
		return {};
	}

	std::span<const std::byte> complete (size_t size) noexcept
	{
		const auto type = __wire::type_and_length::read(buffer_).type.value();
		__wire::type_and_length::write(buffer_, type, size - protocol_type::header_size);
		return buffer_.first(size);
	}

	[[nodiscard]] static size_t integrity_attribute_size (const __integrity::hmac &key) noexcept
	{
		return __wire::attribute_header_size + key.digest_size();
	}

	std::span<const std::byte> append_integrity (__integrity::hmac &key, size_t attribute_size) noexcept
	{
		const auto message = complete(size_ + attribute_size);
		protocol_type::integrity_type::write(key, buffer_.first(message.size()), size_);
		size_ = message.size();
		return message;
	}

	template <typename Fingerprint>
	std::span<const std::byte> append_fingerprint () noexcept
	{
		const auto message = complete(size_ + Fingerprint::size);
		Fingerprint::write(buffer_.subspan(size_).template first<Fingerprint::size>(), buffer_.first(size_));
		size_ = message.size();
		return message;
	}

	void fail (errc error) noexcept
	{
		if (error_ == errc{})
		{
			error_ = error;
		}
		buffer_ = {};
	}

	template <typename Content>
	void write_fields (const Content &content) noexcept
	{
		__message_content::apply_members<__message_content::field_count<Content>()>(
			content,
			[&](const auto &...field) noexcept
			{
				(write_field(field), ...);
			}
		);
	}

	template <typename Field>
	void write_field (const Field &field) noexcept
	{
		using value_type = typename decltype(Field::attribute)::value_type;
		constexpr auto type = Field::attribute.type;
		if constexpr (__field::is_required<Field>)
		{
			append<value_type>(type, *field);
		}
		else if constexpr (__field::is_optional<Field>)
		{
			if (field)
			{
				append<value_type>(type, *field);
			}
		}
		else if constexpr (__field::is_flag<Field>)
		{
			if (field)
			{
				append<value_type>(type, typename value_type::native_type{});
			}
		}
		else
		{
			for (const auto &value: field)
			{
				append<value_type>(type, value);
			}
		}
	}

	template <attribute_value V>
	void append (uint16_t type, const typename V::native_type &value) noexcept
	{
		const auto length = V::size(value);
		if (length < V::min_size || length > V::max_size)
		{
			fail(errc::unexpected_attribute_length);
			return;
		}

		constexpr auto attribute_header_size = __wire::attribute_header_size;
		const auto padded_length = __wire::align_up(length, protocol_type::attribute_alignment);
		if (size_ + attribute_header_size + padded_length > buffer_.size())
		{
			fail(errc::buffer_too_small);
			return;
		}

		const auto attribute = buffer_.subspan(size_, attribute_header_size + padded_length);
		__wire::type_and_length::write(attribute, type, length);
		V::write(buffer_.first(size_), attribute.subspan(attribute_header_size, length), value);
		std::ranges::fill(attribute.subspan(attribute_header_size + length), std::byte{});
		size_ += attribute_header_size + padded_length;
	}
};

} // namespace turner
