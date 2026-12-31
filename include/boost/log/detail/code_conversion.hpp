/*
 *          Copyright Andrey Semashev 2007 - 2026.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   code_conversion.hpp
 * \author Andrey Semashev
 * \date   08.11.2008
 *
 * \brief  This header is the Boost.Log library implementation, see the library documentation
 *         at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 */

#ifndef BOOST_LOG_DETAIL_CODE_CONVERSION_HPP_INCLUDED_
#define BOOST_LOG_DETAIL_CODE_CONVERSION_HPP_INCLUDED_

#include <cstddef>
#include <locale>
#include <string>
#include <boost/core/enable_if.hpp>
#include <boost/log/detail/config.hpp>
#include <boost/log/detail/is_character_type.hpp>
#include <boost/log/detail/header.hpp>

#ifdef BOOST_HAS_PRAGMA_ONCE
#pragma once
#endif

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace aux {

// Implementation note: We have to implement char<->wchar_t conversions even in the absence of the native wchar_t
// type. These conversions are used in sinks, e.g. to convert multibyte strings to wide-character filesystem paths.

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const wchar_t* str1, std::size_t len, std::string& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char* str1, std::size_t len, std::wstring& str2, std::size_t max_size, std::locale const& loc = std::locale());

// The conversion functions for char16_t and char32_t below are implemented in terms of the
// wchar_t conversions, and require wchar_t to use a Unicode encoding,
// see BOOST_LOG_NO_CXX11_CHAR_TYPES_CODECVT in config.hpp.
#if !defined(BOOST_LOG_NO_CXX11_CHAR_TYPES_CODECVT)
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char16_t* str1, std::size_t len, std::string& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char* str1, std::size_t len, std::u16string& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char16_t* str1, std::size_t len, std::wstring& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char32_t* str1, std::size_t len, std::string& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char* str1, std::size_t len, std::u32string& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char32_t* str1, std::size_t len, std::wstring& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char16_t* str1, std::size_t len, std::u32string& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char32_t* str1, std::size_t len, std::u16string& str2, std::size_t max_size, std::locale const& loc = std::locale());
#endif // !defined(BOOST_LOG_NO_CXX11_CHAR_TYPES_CODECVT)

// The conversion functions for char8_t below are implemented in terms of the char16_t/char32_t
// and wchar_t conversions, and require char8_t to be supported by the compiler,
// see BOOST_LOG_NO_CXX20_CHAR8_T_CODECVT in config.hpp.
#if !defined(BOOST_LOG_NO_CXX20_CHAR8_T_CODECVT)
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char8_t* str1, std::size_t len, std::string& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char* str1, std::size_t len, std::u8string& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char8_t* str1, std::size_t len, std::wstring& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const wchar_t* str1, std::size_t len, std::u8string& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char8_t* str1, std::size_t len, std::u16string& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char8_t* str1, std::size_t len, std::u32string& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char16_t* str1, std::size_t len, std::u8string& str2, std::size_t max_size, std::locale const& loc = std::locale());
//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char32_t* str1, std::size_t len, std::u8string& str2, std::size_t max_size, std::locale const& loc = std::locale());
#endif // !defined(BOOST_LOG_NO_CXX20_CHAR8_T_CODECVT)

/*!
 * \brief Trait class that is true for character type pairs that have the same size but use
 *        different character encodings, so that their conversion cannot be implemented as
 *        a simple reinterpretation of the underlying character data.
 *
 * Currently, the only such pair is char8_t and char: char8_t always uses UTF-8 encoding,
 * whereas the encoding of char depends on the locale. The char8_t <-> char conversions are
 * therefore routed to code_convert_impl, which converts the string via wchar_t.
 */
template< typename T, typename U >
struct is_char8_char_pair
{
    static constexpr bool value = false;
};

#if !defined(BOOST_LOG_NO_CXX20_CHAR8_T_CODECVT)
template< >
struct is_char8_char_pair< char8_t, char >
{
    static constexpr bool value = true;
};

template< >
struct is_char8_char_pair< char, char8_t >
{
    static constexpr bool value = true;
};
#endif

//! The function converts one string to the character type of another
template< typename SourceCharT, typename TargetCharT, typename TargetTraitsT, typename TargetAllocatorT >
inline typename boost::enable_if_c<
    is_character_type< SourceCharT >::value && is_character_type< TargetCharT >::value &&
        sizeof(SourceCharT) == sizeof(TargetCharT) && !is_char8_char_pair< SourceCharT, TargetCharT >::value,
    bool
>::type code_convert
(
    const SourceCharT* str1,
    std::size_t len,
    std::basic_string< TargetCharT, TargetTraitsT, TargetAllocatorT >& str2,
    std::size_t max_size,
    std::locale const& = std::locale()
)
{
    std::size_t size_left = str2.size() < max_size ? max_size - str2.size() : static_cast< std::size_t >(0u);
    const bool overflow = len > size_left;
    str2.append(reinterpret_cast< const TargetCharT* >(str1), overflow ? size_left : len);
    return !overflow;
}

//! The function converts one string to the character type of another
template< typename SourceCharT, typename SourceTraitsT, typename SourceAllocatorT, typename TargetCharT, typename TargetTraitsT, typename TargetAllocatorT >
inline typename boost::enable_if_c<
    is_character_type< SourceCharT >::value && is_character_type< TargetCharT >::value &&
        sizeof(SourceCharT) == sizeof(TargetCharT) && !is_char8_char_pair< SourceCharT, TargetCharT >::value,
    bool
>::type code_convert
(
    std::basic_string< SourceCharT, SourceTraitsT, SourceAllocatorT > const& str1,
    std::basic_string< TargetCharT, TargetTraitsT, TargetAllocatorT >& str2,
    std::size_t max_size,
    std::locale const& loc = std::locale()
)
{
    return aux::code_convert(str1.data(), str1.size(), str2, max_size, loc);
}

//! The function converts one string to the character type of another
template< typename SourceCharT, typename SourceTraitsT, typename SourceAllocatorT, typename TargetCharT, typename TargetTraitsT, typename TargetAllocatorT >
inline typename boost::enable_if_c<
    is_character_type< SourceCharT >::value && is_character_type< TargetCharT >::value &&
        sizeof(SourceCharT) == sizeof(TargetCharT) && !is_char8_char_pair< SourceCharT, TargetCharT >::value,
    bool
>::type code_convert
(
    std::basic_string< SourceCharT, SourceTraitsT, SourceAllocatorT > const& str1,
    std::basic_string< TargetCharT, TargetTraitsT, TargetAllocatorT >& str2,
    std::locale const& loc = std::locale()
)
{
    return aux::code_convert(str1.data(), str1.size(), str2, str2.max_size(), loc);
}
//! The function converts one string to the character type of another
template< typename SourceCharT, typename TargetCharT, typename TargetTraitsT, typename TargetAllocatorT >
inline typename boost::enable_if_c<
    is_character_type< SourceCharT >::value && is_character_type< TargetCharT >::value &&
        sizeof(SourceCharT) == sizeof(TargetCharT) && !is_char8_char_pair< SourceCharT, TargetCharT >::value,
    bool
>::type code_convert
(
    const SourceCharT* str1,
    std::size_t len,
    std::basic_string< TargetCharT, TargetTraitsT, TargetAllocatorT >& str2,
    std::locale const& loc = std::locale()
)
{
    return aux::code_convert(str1, len, str2, str2.max_size(), loc);
}

//! The function converts one string to the character type of another
template< typename SourceCharT, typename SourceTraitsT, typename SourceAllocatorT, typename TargetCharT, typename TargetTraitsT, typename TargetAllocatorT >
inline typename boost::enable_if_c<
    is_character_type< SourceCharT >::value && is_character_type< TargetCharT >::value &&
        (sizeof(SourceCharT) != sizeof(TargetCharT) || is_char8_char_pair< SourceCharT, TargetCharT >::value),
    bool
>::type code_convert
(
    std::basic_string< SourceCharT, SourceTraitsT, SourceAllocatorT > const& str1,
    std::basic_string< TargetCharT, TargetTraitsT, TargetAllocatorT >& str2,
    std::locale const& loc = std::locale()
)
{
    return aux::code_convert_impl(str1.c_str(), str1.size(), str2, str2.max_size(), loc);
}

//! The function converts one string to the character type of another
template< typename SourceCharT, typename TargetCharT, typename TargetTraitsT, typename TargetAllocatorT >
inline typename boost::enable_if_c<
    is_character_type< SourceCharT >::value && is_character_type< TargetCharT >::value &&
        (sizeof(SourceCharT) != sizeof(TargetCharT) || is_char8_char_pair< SourceCharT, TargetCharT >::value),
    bool
>::type code_convert
(
    const SourceCharT* str1,
    std::size_t len,
    std::basic_string< TargetCharT, TargetTraitsT, TargetAllocatorT >& str2,
    std::locale const& loc = std::locale()
)
{
    return aux::code_convert_impl(str1, len, str2, str2.max_size(), loc);
}

//! The function converts one string to the character type of another
template< typename SourceCharT, typename SourceTraitsT, typename SourceAllocatorT, typename TargetCharT, typename TargetTraitsT, typename TargetAllocatorT >
inline typename boost::enable_if_c<
    is_character_type< SourceCharT >::value && is_character_type< TargetCharT >::value &&
        (sizeof(SourceCharT) != sizeof(TargetCharT) || is_char8_char_pair< SourceCharT, TargetCharT >::value),
    bool
>::type code_convert
(
    std::basic_string< SourceCharT, SourceTraitsT, SourceAllocatorT > const& str1,
    std::basic_string< TargetCharT, TargetTraitsT, TargetAllocatorT >& str2,
    std::size_t max_size,
    std::locale const& loc = std::locale()
)
{
    return aux::code_convert_impl(str1.c_str(), str1.size(), str2, max_size, loc);
}

//! The function converts one string to the character type of another
template< typename SourceCharT, typename TargetCharT, typename TargetTraitsT, typename TargetAllocatorT >
inline typename boost::enable_if_c<
    is_character_type< SourceCharT >::value && is_character_type< TargetCharT >::value &&
        (sizeof(SourceCharT) != sizeof(TargetCharT) || is_char8_char_pair< SourceCharT, TargetCharT >::value),
    bool
>::type code_convert
(
    const SourceCharT* str1,
    std::size_t len,
    std::basic_string< TargetCharT, TargetTraitsT, TargetAllocatorT >& str2,
    std::size_t max_size,
    std::locale const& loc = std::locale()
)
{
    return aux::code_convert_impl(str1, len, str2, max_size, loc);
}

//! The function converts the passed string to the narrow-character encoding
inline std::string const& to_narrow(std::string const& str)
{
    return str;
}

//! The function converts the passed string to the narrow-character encoding
inline std::string const& to_narrow(std::string const& str, std::locale const&)
{
    return str;
}

//! The function converts the passed string to the narrow-character encoding
inline std::string to_narrow(std::wstring const& str, std::locale const& loc = std::locale())
{
    std::string res;
    aux::code_convert_impl(str.c_str(), str.size(), res, res.max_size(), loc);
    return res;
}

//! The function converts the passed string to the wide-character encoding
inline std::wstring const& to_wide(std::wstring const& str)
{
    return str;
}

//! The function converts the passed string to the wide-character encoding
inline std::wstring const& to_wide(std::wstring const& str, std::locale const&)
{
    return str;
}

//! The function converts the passed string to the wide-character encoding
inline std::wstring to_wide(std::string const& str, std::locale const& loc = std::locale())
{
    std::wstring res;
    aux::code_convert_impl(str.c_str(), str.size(), res, res.max_size(), loc);
    return res;
}

} // namespace aux

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>

#endif // BOOST_LOG_DETAIL_CODE_CONVERSION_HPP_INCLUDED_
