#pragma once

/**
 * \file turner/field.hpp
 * Message content fields
 */

#include <turner/attribute.hpp>
#include <concepts>
#include <cstdint>
#include <type_traits>
#include <utility>

namespace turner
{

namespace __field
{

template <typename T>
constexpr bool is_attribute = false;

template <typename Protocol, typename Value, uint16_t Type>
constexpr bool is_attribute<attribute_type<Protocol, Value, Type>> = true;

template <auto Attribute>
using native_of = typename decltype(Attribute)::value_type::native_type;

template <auto Attribute>
concept valued = is_attribute<std::remove_cv_t<decltype(Attribute)>> && !std::is_empty_v<native_of<Attribute>>;

template <typename U, typename Field>
concept converting_argument = !std::same_as<std::remove_cvref_t<U>, Field>
	&& !(std::is_arithmetic_v<std::remove_cvref_t<U>> && std::is_arithmetic_v<typename Field::native_type>)
	&& std::convertible_to<U, typename Field::native_type>;

template <typename U, typename Field>
concept comparable = !std::same_as<U, Field> && requires(const typename Field::native_type &native, const U &value)
{
	{ native == value } -> std::convertible_to<bool>;
};

} // namespace __field

/**
 * Field that holds value of \a Attribute, which has one. Constructed from anything convertible to native type, field
 * of another attribute included, or from native type's non-explicit constructor arguments as <tt>{{args}}</tt>.
 * Arithmetic value converts to arithmetic native type at the call site. Compared with anything its value compares
 * with. Has no default constructor: omitting the field in a designated initializer fails to compile.
 */
template <auto Attribute>
	requires __field::valued<Attribute>
class required
{
public:

	/// Attribute of the field
	static constexpr auto attribute = Attribute;

	/// Native type of attribute value
	using native_type = __field::native_of<Attribute>;

	/// Construct with \a value
	template <typename U>
		requires __field::converting_argument<U, required>
	constexpr required (U &&value) noexcept
		: value_{std::forward<U>(value)}
	{
	}

	/// Construct with \a value
	constexpr required (const native_type &value) noexcept
		: value_{value}
	{
	}

	/// Return value
	[[nodiscard]] constexpr const native_type &operator* () const noexcept
	{
		return value_;
	}

	/// Return value, for member access
	[[nodiscard]] constexpr const native_type *operator-> () const noexcept
	{
		return &value_;
	}

	/// Return value
	[[nodiscard]] constexpr operator const native_type & () const noexcept
	{
		return value_;
	}

	/// Not available: field is always present
	explicit operator bool () const = delete;

	/// Return true if value of \a a equals \a b
	template <std::same_as<required> R, __field::comparable<required> U>
	[[nodiscard]] friend constexpr bool operator== (const R &a, const U &b) noexcept
	{
		return a.value_ == b;
	}

	/// Return true if values of \a a and \a b are equal
	[[nodiscard]] friend constexpr bool operator== (const required &a, const required &b) noexcept
		requires std::equality_comparable<native_type>
	{
		return a.value_ == b.value_;
	}

private:

	native_type value_;
};

} // namespace turner
