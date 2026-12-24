#pragma once

/**
 * \file turner/reader.hpp
 * Message reader
 */

#include <turner/__wire.hpp>
#include <turner/attribute.hpp>
#include <turner/error.hpp>
#include <turner/field.hpp>
#include <turner/integrity.hpp>
#include <turner/method.hpp>
#include <turner/value.hpp>
#include <turner/writer.hpp>
#include <pal/packed_struct.hpp>
#include <pal/result.hpp>
#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <utility>

namespace turner
{

template <typename Protocol, typename... H>
class message_dispatcher;

namespace __reader
{

template <typename Protocol>
const typename Protocol::transaction_id &transaction_id (std::span<std::byte> buffer) noexcept
{
	using id_type = typename Protocol::transaction_id;
	return pal::packed_as<id_type>(buffer.subspan<Protocol::transaction_id_offset, sizeof(id_type)>());
}

template <typename Protocol>
size_t message_size (std::span<const std::byte> buffer) noexcept
{
	return Protocol::header_size + __wire::type_and_length::read(buffer).length;
}

template <attribute_value Value>
[[nodiscard]] pal::result<typename Value::native_type> read_value (
	std::span<const std::byte> message,
	std::span<const std::byte> value) noexcept
{
	if (value.size() < Value::min_size || value.size() > Value::max_size)
	{
		return make_unexpected(errc::unexpected_attribute_length);
	}
	return Value::read(message, value);
}

template <typename List>
struct list_values;

template <typename... Attribute>
struct list_values<attribute_list<Attribute...>>
{
	using type = std::tuple<pal::result<typename Attribute::value_type::native_type>...>;
};

template <typename... Attribute, typename Attributes, size_t... I>
[[nodiscard]] typename list_values<attribute_list<Attribute...>>::type read_list (
	attribute_list<Attribute...>,
	std::span<const std::byte> message,
	Attributes attributes,
	std::index_sequence<I...>) noexcept
{
	const auto not_found = make_unexpected(errc::attribute_not_found);
	typename list_values<attribute_list<Attribute...>>::type values{(static_cast<void>(I), not_found)...};
	bool seen[sizeof...(I)]{};
	size_t remaining = sizeof...(I);

	for (const auto attribute: attributes)
	{
		const auto read_first = [&]<size_t N, typename A>() noexcept
		{
			if (attribute.type != A::type)
			{
				return false;
			}
			if (!seen[N])
			{
				seen[N] = true;
				std::get<N>(values) = read_value<typename A::value_type>(message, attribute.value);
				--remaining;
			}
			return true;
		};
		std::ignore = (read_first.template operator()<I, Attribute>() || ...);
		if (remaining == 0)
		{
			break;
		}
	}
	return values;
}

template <size_t Index, typename Field>
[[nodiscard]] bool read_field (
	Field &field,
	uint32_t &found,
	const wire_attribute &attribute,
	std::span<const std::byte> message,
	pal::result<void> &status) noexcept
{
	if (attribute.type != Field::attribute.type)
	{
		return false;
	}
	constexpr uint32_t bit = uint32_t{1} << Index;
	if constexpr (!__field::is_repeated<Field>)
	{
		if (found & bit)
		{
			return true;
		}
	}

	const auto value = read_value<typename decltype(Field::attribute)::value_type>(message, attribute.value);
	if (!value)
	{
		status = pal::unexpected{value.error()};
	}
	else if constexpr (__field::is_repeated<Field>)
	{
		if (field.size() == Field::capacity)
		{
			status = pal::unexpected{make_error_code(errc::too_many_attributes)};
		}
		else
		{
			field.push_back(*value);
		}
	}
	else
	{
		if constexpr (__field::is_flag<Field>)
		{
			field = true;
		}
		else if constexpr (__field::is_required<Field>)
		{
			__field::access::set(field, *value);
		}
		else
		{
			field.emplace(*value);
		}
		found |= bit;
	}
	return true;
}

template <typename Content, typename Attributes, typename... Field, size_t... I>
[[nodiscard]] pal::result<void> read_fields (
	Content &content,
	std::span<const std::byte> message,
	Attributes attributes,
	__message_content::field_list<Field...>,
	std::index_sequence<I...>) noexcept
{
	if constexpr (sizeof...(Field) == 0)
	{
		return {};
	}
	else
	{
		constexpr uint32_t single = ((__field::is_repeated<Field> ? 0 : uint32_t{1} << I) | ...);
		constexpr uint32_t required = ((__field::is_required<Field> ? uint32_t{1} << I : 0) | ...);
		constexpr bool any_repeated = (__field::is_repeated<Field> || ...);

		return __message_content::apply_members<sizeof...(Field)>(
			content,
			[&attributes, message](Field &...field) noexcept
			{
				uint32_t found = 0;
				pal::result<void> status{};
				for (const auto attribute: attributes)
				{
					if constexpr (!any_repeated)
					{
						if (found == single)
						{
							break;
						}
					}
					std::ignore = (read_field<I>(field, found, attribute, message, status) || ...);
					if (!status && status.error() != errc::too_many_attributes)
					{
						return status;
					}
				}
				if (status && (found & required) != required)
				{
					status = pal::unexpected{make_error_code(errc::attribute_not_found)};
				}
				return status;
			}
		);
	}
}

template <typename Content, typename Attributes, typename... Field, size_t... I>
[[nodiscard]] pal::result<Content> read_content (
	std::span<const std::byte> message,
	Attributes attributes,
	__message_content::field_list<Field...> fields,
	std::index_sequence<I...> indices) noexcept
{
	auto result = __message_content::make<Content, pal::result<Content>, Field...>();
	if (const auto status = read_fields(*result, message, attributes, fields, indices); !status)
	{
		result = pal::unexpected{status.error()};
	}
	return result;
}

template <typename... Field>
consteval std::array<uint16_t, sizeof...(Field)> types_of (__message_content::field_list<Field...>) noexcept
{
	return {Field::attribute.type...};
}

template <typename... Content>
consteval auto join_field_types () noexcept
{
	std::array<uint16_t, (__message_content::field_count<Content>() + ... + 0)> types{};
	auto out = types.begin();
	((out = std::ranges::copy(types_of(__message_content::fields<Content>{}), out).out), ...);
	return types;
}

template <typename... Content>
inline constexpr auto field_types = join_field_types<Content...>();

template <typename... Content>
consteval bool distinct_fields () noexcept
{
	return []<size_t... I>(std::index_sequence<I...>) noexcept
	{
		return __attribute_list::distinct<field_types<Content...>[I]...>();
	}(std::make_index_sequence<field_types<Content...>.size()>{});
}

template <typename... Content>
concept distinct_field_types = distinct_fields<Content...>();

template <typename Content>
concept success_content = std::same_as<
	__message_content::base_of<Content>,
	typename __message_content::base_of<Content>::method_type::success_type
>;

template <typename Content>
concept failure_content = std::same_as<
	__message_content::base_of<Content>,
	typename __message_content::base_of<Content>::method_type::failure_type
>;

} // namespace __reader

/// Iterator over values of attributes of type \a Type in validated \a Protocol message. Each element is
/// result of reading one such attribute with \a Value. Elements are returned by value: with algorithms that
/// need more than single pass, use those of \c std::ranges.
template <typename Protocol, attribute_value Value, uint16_t Type>
class attribute_value_iterator
{
public:

	/// Iterator difference type
	using difference_type = std::ptrdiff_t;

	/// Iterator value type
	using value_type = pal::result<typename Value::native_type>;

	/// Construct iterator that refers to no attribute
	attribute_value_iterator () noexcept = default;

	/// Construct iterator to value of first attribute of type \a Type in \a attributes of \a message
	attribute_value_iterator (
		std::ranges::subrange<wire_attribute_iterator<Protocol>> attributes,
		std::span<const std::byte> message) noexcept
		: current_{attributes.begin()}
		, end_{attributes.end()}
		, message_{message}
	{
		skip_other_types();
	}

	/// Return result of reading current attribute
	[[nodiscard]] value_type operator* () const noexcept
	{
		return __reader::read_value<Value>(message_, current_->value);
	}

	/// Return result of reading current attribute, for member access
	[[nodiscard]] __iterator::arrow_proxy<value_type> operator-> () const noexcept
	{
		return {**this};
	}

	/// Advance to next attribute of type \a Type
	attribute_value_iterator &operator++ () noexcept
	{
		++current_;
		skip_other_types();
		return *this;
	}

	/// Advance to next attribute of type \a Type, return iterator to current one
	attribute_value_iterator operator++ (int) noexcept
	{
		auto current = *this;
		++*this;
		return current;
	}

	/// Return true if \a a and \a b refer to same attribute
	friend bool operator== (const attribute_value_iterator &a, const attribute_value_iterator &b) noexcept
	{
		return a.current_ == b.current_;
	}

private:

	wire_attribute_iterator<Protocol> current_;
	wire_attribute_iterator<Protocol> end_;
	std::span<const std::byte> message_;

	void skip_other_types () noexcept
	{
		while (current_ != end_ && current_->type != Type)
		{
			++current_;
		}
	}
};

/// Validated \a Protocol message. Created by \c Protocol::parse().
template <typename Protocol>
class message_reader
{
public:

	/// Protocol the message was parsed as
	using protocol_type = Protocol;

	/// Iterator over message attributes
	using wire_attribute_iterator = turner::wire_attribute_iterator<Protocol>;

	/// Iterator over values of every occurrence of \a Attribute in message
	template <auto Attribute>
	using attribute_value_iterator = turner::attribute_value_iterator<
		Protocol,
		typename decltype(Attribute)::value_type,
		decltype(Attribute)::type
	>;

	/// Range of values of every occurrence of \a Attribute in message: what read_each() returns
	template <auto Attribute>
	using attribute_value_range = std::ranges::subrange<attribute_value_iterator<Attribute>>;

	/// Tuple of results of reading attributes of \a List, in list order: what read(list) returns
	template <auto List>
	using attribute_values = typename __reader::list_values<std::remove_cvref_t<decltype(List)>>::type;

	/// Return message size in bytes, header included
	[[nodiscard]] size_t size () const noexcept
	{
		return __reader::message_size<Protocol>(buffer_);
	}

	/// Return message type as it appears in message header (host byte order)
	[[nodiscard]] uint16_t type () const noexcept
	{
		return __wire::type_and_length::read(buffer_).type;
	}

	/// Return message transaction ID. Reference is valid while its bytes in the buffer are unchanged.
	[[nodiscard]] const typename Protocol::transaction_id &transaction_id () const noexcept
	{
		return __reader::transaction_id<Protocol>(buffer_);
	}

	/// Return message attributes as they appear in message, in message order. Attributes end at first integrity
	/// attribute or FINGERPRINT: these and anything following them are not returned, here or by other readers
	/// of attributes.
	[[nodiscard]] std::ranges::subrange<wire_attribute_iterator> wire_attributes () const noexcept
	{
		const std::span<const std::byte> attributes = buffer_.first(Protocol::header_size + attributes_end_)
			.subspan(__wire::attributes_offset<Protocol>)
		;
		return {wire_attribute_iterator{attributes}, wire_attribute_iterator{attributes.last(0)}};
	}

	/// Return value of first occurrence of given attribute in message. Fails with errc::attribute_not_found
	/// if there is none, and with errc::unexpected_attribute_length or errc::unexpected_attribute_value if it
	/// is malformed.
	template <typename P, attribute_value V, uint16_t Type>
		requires usable_with<attribute_type<P, V, Type>, Protocol>
	[[nodiscard]] pal::result<typename V::native_type> read (attribute_type<P, V, Type>) const noexcept
	{
		for (const auto attribute: wire_attributes())
		{
			if (attribute.type == Type)
			{
				return __reader::read_value<V>(message(), attribute.value);
			}
		}
		return make_unexpected(errc::attribute_not_found);
	}

	/// Return value of first occurrence of \a attribute in message, or \a fallback if there is none. Fails
	/// with errc::unexpected_attribute_length or errc::unexpected_attribute_value if the attribute is
	/// malformed. Not available for attribute without value (flag): use read() to test its presence.
	template <typename P, attribute_value V, uint16_t Type>
		requires usable_with<attribute_type<P, V, Type>, Protocol>
			&& (!std::is_empty_v<typename V::native_type>)
	[[nodiscard]] pal::result<typename V::native_type> read_or (
		attribute_type<P, V, Type> attribute,
		const typename V::native_type &fallback) const noexcept
	{
		auto value = read(attribute);
		if (!value && value.error() == errc::attribute_not_found)
		{
			return fallback;
		}
		return value;
	}

	/// Not available: value of attribute refers to bytes it does not own, \a fallback temporary would be
	/// destroyed while returned value still refers to it.
	template <typename P, attribute_value V, uint16_t Type, typename Fallback>
		requires usable_with<attribute_type<P, V, Type>, Protocol>
			&& __attribute_value::dangling_fallback<typename V::native_type, Fallback>
	pal::result<typename V::native_type> read_or (attribute_type<P, V, Type>, Fallback &&fallback) const = delete;

	/// Return range of values of every occurrence of given attribute in message, in message order. Each
	/// element is result of reading one occurrence: value, or errc::unexpected_attribute_length or
	/// errc::unexpected_attribute_value if that occurrence is malformed.
	template <typename P, attribute_value V, uint16_t Type>
		requires usable_with<attribute_type<P, V, Type>, Protocol>
	[[nodiscard]] attribute_value_range<attribute<P, V, Type>> read_each (
		attribute_type<P, V, Type>) const noexcept
	{
		using iterator = attribute_value_iterator<attribute<P, V, Type>>;
		const auto attributes = wire_attributes();
		return
		{
			iterator{attributes, message()},
			iterator{{attributes.end(), attributes.end()}, message()},
		};
	}

	/// Return values of first occurrence of each attribute of \a list, in list order, reading message once.
	/// Each element is what read() returns for its attribute.
	template <typename... Attribute>
		requires usable_with<attribute_list<Attribute...>, Protocol>
	[[nodiscard]] attribute_values<attribute_list<Attribute...>{}> read (
		attribute_list<Attribute...> list) const noexcept
	{
		return __reader::read_list(
			list,
			message(),
			wire_attributes(),
			std::make_index_sequence<sizeof...(Attribute)>{}
		);
	}

	/// Return \a Content read from message in one pass. Each field takes:
	/// - required, optional: first occurrence of its attribute
	/// - flag: presence of its attribute
	/// - repeated: every occurrence of its attribute, in message order
	///
	/// Fails, in this precedence, with:
	/// - errc::unexpected_attribute_length or errc::unexpected_attribute_value: first malformed occurrence read
	/// - errc::too_many_attributes: repeated field's attribute occurs more often than the field holds
	/// - errc::attribute_not_found: required field's attribute is absent
	template <message_content Content>
		requires __message_content::usable<Content, Protocol>
	[[nodiscard]] pal::result<Content> read () const noexcept
	{
		return __reader::read_content<Content>(
			message(),
			wire_attributes(),
			__message_content::fields<Content>{},
			std::make_index_sequence<__message_content::field_count<Content>()>{}
		);
	}

	/// Turn request into writer of its response, in place, with attributes of \a content written. \a content is
	/// success or failure of a method, which sets class of response; the method is not checked against request.
	/// Message type keeps method of request, with class bits replaced; transaction ID and Magic Cookie are kept.
	///
	/// Preconditions, not checked:
	/// - message is a request
	/// - \a content does not refer to bytes of the message
	///
	/// Request and everything read from it are invalid after the call, also if writer later fails. For a fallback
	/// response, copy transaction_id() beforehand and start a message_writer with it and failure content of the
	/// method. Hold reader by value so that its later use is reported as use after move.
	template <message_content Content>
		requires __message_content::usable<Content, Protocol>
			&& __message_content::has_method_message<Content>
			&& (__reader::success_content<Content> || __reader::failure_content<Content>)
	[[nodiscard]] message_writer<Protocol> to_response (const Content &content) && noexcept
	{
		constexpr auto response_class = __reader::success_content<Content>
			? message_class::success
			: message_class::failure;
		return start_response<response_class>(content);
	}

	/// As to_response(const Content &), for \a content without method base: response class is \a Class.
	template <message_class Class, message_content Content>
		requires (Class == message_class::success || Class == message_class::failure)
			&& __message_content::usable<Content, Protocol>
			&& (!__message_content::has_method_message<Content>)
	[[nodiscard]] message_writer<Protocol> to_response (const Content &content) && noexcept
	{
		return start_response<Class>(content);
	}

	/// As to_response(const Content &), with the response written into \a target: in place if \a target starts at
	/// first byte of the message, otherwise message header is copied there and bytes of the message are unchanged.
	/// Writer fails with errc::buffer_too_small if header does not fit into \a target.
	///
	/// Precondition, not checked: \a target starts at first byte of the message or does not overlap it.
	template <message_content Content>
		requires __message_content::usable<Content, Protocol>
			&& __message_content::has_method_message<Content>
			&& (__reader::success_content<Content> || __reader::failure_content<Content>)
	[[nodiscard]] message_writer<Protocol> to_response (
		std::span<std::byte> target,
		const Content &content) && noexcept
	{
		constexpr auto response_class = __reader::success_content<Content>
			? message_class::success
			: message_class::failure;
		return start_response<response_class>(target, content);
	}

	/// As to_response(std::span<std::byte>, const Content &), for \a content without method base: response class is
	/// \a Class.
	template <message_class Class, message_content Content>
		requires (Class == message_class::success || Class == message_class::failure)
			&& __message_content::usable<Content, Protocol>
			&& (!__message_content::has_method_message<Content>)
	[[nodiscard]] message_writer<Protocol> to_response (
		std::span<std::byte> target,
		const Content &content) && noexcept
	{
		return start_response<Class>(target, content);
	}

	/// Return comprehension-required attribute types present in message but not listed in given list, each
	/// once, in message order. Types beyond attribute_type_list::capacity are dropped.
	template <typename... Attribute>
		requires usable_with<attribute_list<Attribute...>, Protocol>
	[[nodiscard]] attribute_type_list unknown (attribute_list<Attribute...>) const noexcept
	{
		return unknown_types(
			[](uint16_t attribute_type) noexcept
			{
				return __attribute_list::contains<Attribute...>(attribute_type);
			}
		);
	}

	/// Return comprehension-required attribute types present in message but not attribute of any field of
	/// \a Content, each once, in message order. Types beyond attribute_type_list::capacity are dropped. Fails to
	/// compile if an attribute is field of more than one \a Content.
	template <message_content... Content>
		requires (sizeof...(Content) > 0)
			&& (__message_content::usable<Content, Protocol> && ...)
			&& __reader::distinct_field_types<Content...>
	[[nodiscard]] attribute_type_list unknown () const noexcept
	{
		return unknown_types(
			[](uint16_t attribute_type) noexcept
			{
				return std::ranges::find(__reader::field_types<Content...>, attribute_type)
					!= __reader::field_types<Content...>.end();
			}
		);
	}

	/// Return algorithm of message integrity attribute. For STUN and TURN, MESSAGE-INTEGRITY counts only as first
	/// integrity attribute, and MESSAGE-INTEGRITY-SHA256 only as first one or directly following first
	/// MESSAGE-INTEGRITY, when it is preferred.
	[[nodiscard]] integrity_algorithm integrity () const noexcept
	{
		return Protocol::integrity_type::algorithm(message(), attributes_end_);
	}

	/// Verify message integrity attribute with \a key. Fails with errc::integrity_missing if message has no
	/// integrity attribute of \a key algorithm that counts as described in integrity(), and with
	/// errc::integrity_mismatch if its value differs.
	template <typename P>
		requires std::derived_from<Protocol, P>
	[[nodiscard]] pal::result<void> verify (integrity_key<P> &key) const noexcept
	{
		return Protocol::integrity_type::verify(key.hmac_, message(), attributes_end_);
	}

private:

	std::span<std::byte> buffer_;
	uint16_t attributes_end_;

	message_reader (std::span<std::byte> buffer, uint16_t attributes_end) noexcept
		: buffer_{buffer}
		, attributes_end_{attributes_end}
	{
	}

	[[nodiscard]] std::span<const std::byte> message () const noexcept
	{
		return buffer_.first(__reader::message_size<Protocol>(buffer_));
	}

	template <message_class Class, typename Content>
	[[nodiscard]] message_writer<Protocol> start_response (const Content &content) const noexcept
	{
		message_writer<Protocol> writer{buffer_, __method::response_type<Protocol, Class>(type())};
		writer.write_fields(content);
		return writer;
	}

	template <message_class Class, typename Content>
	[[nodiscard]] message_writer<Protocol> start_response (
		std::span<std::byte> target,
		const Content &content) const noexcept
	{
		const auto response_type = __method::response_type<Protocol, Class>(type());
		auto writer = target.data() == buffer_.data()
			? message_writer<Protocol>{target, response_type}
			: message_writer<Protocol>{target, transaction_id(), response_type}
		;
		writer.write_fields(content);
		return writer;
	}

	template <typename Known>
	[[nodiscard]] attribute_type_list unknown_types (Known known) const noexcept
	{
		attribute_type_list types;
		for (const auto attribute: wire_attributes())
		{
			if (types.size() == attribute_type_list::capacity)
			{
				break;
			}
			if (__wire::comprehension_required(attribute.type)
				&& !known(attribute.type)
				&& std::ranges::find(types, attribute.type) == types.end())
			{
				types.push_back(attribute.type);
			}
		}
		return types;
	}

	template <typename Content>
	[[nodiscard]] pal::result<void> read_into (Content &content) const noexcept
	{
		return __reader::read_fields(
			content,
			message(),
			wire_attributes(),
			__message_content::fields<Content>{},
			std::make_index_sequence<__message_content::field_count<Content>()>{}
		);
	}

	friend Protocol;

	template <typename, typename...>
	friend class message_dispatcher;
};

} // namespace turner
