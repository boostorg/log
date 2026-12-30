/*
 *          Copyright Andrey Semashev 2007 - 2026.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   code_conversion.cpp
 * \author Andrey Semashev
 * \date   08.11.2008
 *
 * \brief  This header is the Boost.Log library implementation, see the library documentation
 *         at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 */

#include <boost/log/detail/config.hpp>
#include <cstddef>
#include <locale>
#include <string>
#include <stdexcept>
#include <algorithm>
#include <boost/log/exceptions.hpp>
#include <boost/log/detail/code_conversion.hpp>
#if defined(BOOST_WINDOWS)
#include <cstring>
#include <limits>
#include <boost/winapi/get_last_error.hpp>
#include <boost/winapi/character_code_conversion.hpp>
#endif
#include <boost/log/detail/header.hpp>

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace aux {

namespace {

//! The function performs character conversion with the specified facet
template< typename LocalCharT >
inline std::codecvt_base::result convert(
    std::codecvt< LocalCharT, char, std::mbstate_t > const& fac,
    std::mbstate_t& state,
    const char*& src_begin,
    const char* src_end,
    LocalCharT*& dst_begin,
    LocalCharT* dst_end)
{
    return fac.in(state, src_begin, src_end, src_begin, dst_begin, dst_end, dst_begin);
}

//! The function performs character conversion with the specified facet
template< typename LocalCharT >
inline std::codecvt_base::result convert(
    std::codecvt< LocalCharT, char, std::mbstate_t > const& fac,
    std::mbstate_t& state,
    const LocalCharT*& src_begin,
    const LocalCharT* src_end,
    char*& dst_begin,
    char* dst_end)
{
    return fac.out(state, src_begin, src_end, src_begin, dst_begin, dst_end, dst_begin);
}

} // namespace

#if defined(BOOST_MSVC)
#pragma warning(push)
// conversion from 'X' to 'Y', possible loss of data
// This warning is triggered for the noconv case below, where we convert wchar_t to char if the locale facet
// reports that no code conversion is needed. In such a case, no data loss will happen.
#pragma warning(disable: 4244)
#endif

template< typename SourceCharT, typename TargetCharT, typename FacetT >
inline std::size_t code_convert(const SourceCharT* begin, const SourceCharT* end, std::basic_string< TargetCharT >& converted, std::size_t max_size, FacetT const& fac)
{
    using state_type = typename FacetT::state_type;
    TargetCharT converted_buffer[256];

    const SourceCharT* const original_begin = begin;
    state_type state = state_type();
    std::size_t buf_size = (std::min)(max_size, sizeof(converted_buffer) / sizeof(*converted_buffer));
    while (begin != end && buf_size > 0u)
    {
        TargetCharT* dest = converted_buffer;
        std::codecvt_base::result res = convert(
            fac,
            state,
            begin,
            end,
            dest,
            dest + buf_size);

        switch (res)
        {
        case std::codecvt_base::ok:
            // All characters were successfully converted
            // NOTE: MSVC 11 also returns ok when the source buffer was only partially consumed, so we also check that the begin pointer has reached the end.
            converted.append(converted_buffer, dest);
            max_size -= dest - converted_buffer;
            break;

        case std::codecvt_base::noconv:
            {
                // Not possible, unless both character types are actually equivalent
                const std::size_t size = (std::min)(max_size, static_cast< std::size_t >(end - begin));
                converted.append(begin, begin + size);
                begin += size;
                max_size -= size;
            }
            goto done;

        case std::codecvt_base::partial:
            // Some characters were converted, some were not
            if (dest != converted_buffer)
            {
                // Some conversion took place, so it seems like
                // the destination buffer might not have been long enough
                converted.append(converted_buffer, dest);
                max_size -= dest - converted_buffer;

                // ...and go on for the next part
                break;
            }
            else
            {
                // Nothing was converted
                if (begin == end)
                    goto done;

                // Looks like the tail of the source buffer contains only part of the last character.
                // In this case we intentionally fall through to throw an exception.
            }
            BOOST_FALLTHROUGH;

        default: // std::codecvt_base::error
            BOOST_LOG_THROW_DESCR(conversion_error, "Could not convert character encoding");
        }

        buf_size = (std::min)(max_size, sizeof(converted_buffer) / sizeof(*converted_buffer));
    }

done:
    return static_cast< std::size_t >(begin - original_begin);
}

#if defined(BOOST_MSVC)
#pragma warning(pop)
#endif

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const wchar_t* str1, std::size_t len, std::string& str2, std::size_t max_size, std::locale const& loc)
{
    return code_convert(str1, str1 + len, str2, max_size, std::use_facet< std::codecvt< wchar_t, char, std::mbstate_t > >(loc)) == len;
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char* str1, std::size_t len, std::wstring& str2, std::size_t max_size, std::locale const& loc)
{
    return code_convert(str1, str1 + len, str2, max_size, std::use_facet< std::codecvt< wchar_t, char, std::mbstate_t > >(loc)) == len;
}

#if !defined(BOOST_LOG_NO_CXX11_CHAR_TYPES_CODECVT)

namespace {

/*!
 * Converts a UTF-16 string to UTF-32.
 *
 * The function throws a \c conversion_error exception if the input string is not a valid UTF-16 string.
 */
std::u32string utf16_to_utf32(const char16_t* str, std::size_t len)
{
    std::u32string res;
    res.reserve(len);
    for (std::size_t pos = 0u; pos < len; ++pos)
    {
        const char16_t c = str[pos];
        char32_t c32 = static_cast< char32_t >(c);
        if ((c & 0xFC00u) == 0xD800u)
        {
            // This is a leading surrogate, which must be followed by a trailing surrogate
            if (BOOST_UNLIKELY(c > 0xDBFFu))
                BOOST_LOG_THROW_DESCR(conversion_error, "Unexpected trailing surrogate in UTF-16 string");

            ++pos;
            if (BOOST_UNLIKELY(pos == len))
                BOOST_LOG_THROW_DESCR(conversion_error, "Truncated surrogate pair in UTF-16 string");

            const char16_t c2 = str[pos];
            if (BOOST_UNLIKELY(c2 < 0xDC00u || c2 > 0xDFFFu))
                BOOST_LOG_THROW_DESCR(conversion_error, "Invalid surrogate pair in UTF-16 string");

            c32 = static_cast< char32_t >(0x10000u + ((c - 0xD800u) << 10u) + (c2 - 0xDC00u));
        }

        res.push_back(c32);
    }

    return res;
}

/*!
 * Converts a UTF-32 string to UTF-16.
 *
 * The function throws a \c conversion_error exception if the input string contains invalid code points.
 */
std::u16string utf32_to_utf16(const char32_t* str, std::size_t len)
{
    std::u16string res;
    res.reserve(len);
    for (std::size_t pos = 0u; pos < len; ++pos)
    {
        const char32_t c = str[pos];
        if (c <= 0xFFFFu)
        {
            if (BOOST_UNLIKELY(c >= 0xD800u))
                BOOST_LOG_THROW_DESCR(conversion_error, "Surrogate code point in UTF-32 string");

            res.push_back(static_cast< char16_t >(c));
        }
        else
        {
            if (BOOST_UNLIKELY(c > 0x10FFFFu))
                BOOST_LOG_THROW_DESCR(conversion_error, "Invalid code point in UTF-32 string");

            res.push_back(static_cast< char16_t >(0xD800u + ((c - 0x10000u) >> 10u)));
            res.push_back(static_cast< char16_t >(0xDC00u + (c & 0x3FFu)));
        }
    }

    return res;
}

/*!
 * Appends the source string to the target string, truncated at the maximum target size.
 *
 * \returns \c false if the appended string was truncated, \c true otherwise.
 */
template< typename TargetCharT, typename TargetTraitsT, typename TargetAllocatorT >
bool append_string_truncated(
    std::basic_string< TargetCharT, TargetTraitsT, TargetAllocatorT >& str2,
    const TargetCharT* str,
    std::size_t len,
    std::size_t max_size)
{
    const std::size_t size_left = str2.size() < max_size ? max_size - str2.size() : static_cast< std::size_t >(0u);
    const bool overflow = len > size_left;
    str2.append(str, overflow ? size_left : len);
    return !overflow;
}

} // namespace

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char16_t* str1, std::size_t len, std::string& str2, std::size_t max_size, std::locale const& loc)
{
    std::codecvt< wchar_t, char, std::mbstate_t > const& fac = std::use_facet< std::codecvt< wchar_t, char, std::mbstate_t > >(loc);
    const std::size_t size_left = str2.size() < max_size ? max_size - str2.size() : static_cast< std::size_t >(0u);
    BOOST_IF_CONSTEXPR (sizeof(char16_t) == sizeof(wchar_t))
    {
        // wchar_t uses UTF-16 encoding, so no Unicode conversion is needed
        const wchar_t* wstr = reinterpret_cast< const wchar_t* >(str1);
        return code_convert(wstr, wstr + len, str2, size_left, fac) == len;
    }
    else
    {
        // wchar_t uses UTF-32 encoding, so convert the string from UTF-16 to UTF-32 first
        const std::u32string u32str = utf16_to_utf32(str1, len);
        const wchar_t* wstr = reinterpret_cast< const wchar_t* >(u32str.c_str());
        const std::size_t u32len = u32str.size();
        return code_convert(wstr, wstr + u32len, str2, size_left, fac) == u32len;
    }
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char* str1, std::size_t len, std::u16string& str2, std::size_t max_size, std::locale const& loc)
{
    std::wstring wstr;
    code_convert(str1, str1 + len, wstr, wstr.max_size(), std::use_facet< std::codecvt< wchar_t, char, std::mbstate_t > >(loc));
    BOOST_IF_CONSTEXPR (sizeof(char16_t) == sizeof(wchar_t))
    {
        // wchar_t uses UTF-16 encoding, so no Unicode conversion is needed
        return append_string_truncated(str2, reinterpret_cast< const char16_t* >(wstr.c_str()), wstr.size(), max_size);
    }
    else
    {
        // wchar_t uses UTF-32 encoding, so convert the string from UTF-32 to UTF-16
        const std::u16string u16str = utf32_to_utf16(reinterpret_cast< const char32_t* >(wstr.c_str()), wstr.size());
        return append_string_truncated(str2, u16str.c_str(), u16str.size(), max_size);
    }
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char16_t* str1, std::size_t len, std::wstring& str2, std::size_t max_size, std::locale const& loc)
{
    BOOST_IF_CONSTEXPR (sizeof(char16_t) == sizeof(wchar_t))
    {
        // wchar_t uses UTF-16 encoding, so no Unicode conversion is needed
        return append_string_truncated(str2, reinterpret_cast< const wchar_t* >(str1), len, max_size);
    }
    else
    {
        // wchar_t uses UTF-32 encoding, so convert the string from UTF-16 to UTF-32 first
        const std::u32string u32str = utf16_to_utf32(str1, len);
        return append_string_truncated(str2, reinterpret_cast< const wchar_t* >(u32str.c_str()), u32str.size(), max_size);
    }
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char32_t* str1, std::size_t len, std::string& str2, std::size_t max_size, std::locale const& loc)
{
    std::codecvt< wchar_t, char, std::mbstate_t > const& fac = std::use_facet< std::codecvt< wchar_t, char, std::mbstate_t > >(loc);
    const std::size_t size_left = str2.size() < max_size ? max_size - str2.size() : static_cast< std::size_t >(0u);
    BOOST_IF_CONSTEXPR (sizeof(char32_t) == sizeof(wchar_t))
    {
        // wchar_t uses UTF-32 encoding, so no Unicode conversion is needed
        const wchar_t* wstr = reinterpret_cast< const wchar_t* >(str1);
        return code_convert(wstr, wstr + len, str2, size_left, fac) == len;
    }
    else
    {
        // wchar_t uses UTF-16 encoding, so convert the string from UTF-32 to UTF-16 first
        const std::u16string u16str = utf32_to_utf16(str1, len);
        const wchar_t* wstr = reinterpret_cast< const wchar_t* >(u16str.c_str());
        const std::size_t u16len = u16str.size();
        return code_convert(wstr, wstr + u16len, str2, size_left, fac) == u16len;
    }
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char* str1, std::size_t len, std::u32string& str2, std::size_t max_size, std::locale const& loc)
{
    std::wstring wstr;
    code_convert(str1, str1 + len, wstr, wstr.max_size(), std::use_facet< std::codecvt< wchar_t, char, std::mbstate_t > >(loc));
    BOOST_IF_CONSTEXPR (sizeof(char32_t) == sizeof(wchar_t))
    {
        // wchar_t uses UTF-32 encoding, so no Unicode conversion is needed
        return append_string_truncated(str2, reinterpret_cast< const char32_t* >(wstr.c_str()), wstr.size(), max_size);
    }
    else
    {
        // wchar_t uses UTF-16 encoding, so convert the string from UTF-16 to UTF-32
        const std::u32string u32str = utf16_to_utf32(reinterpret_cast< const char16_t* >(wstr.c_str()), wstr.size());
        return append_string_truncated(str2, u32str.c_str(), u32str.size(), max_size);
    }
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char32_t* str1, std::size_t len, std::wstring& str2, std::size_t max_size, std::locale const& loc)
{
    BOOST_IF_CONSTEXPR (sizeof(char32_t) == sizeof(wchar_t))
    {
        // wchar_t uses UTF-32 encoding, so no Unicode conversion is needed
        return append_string_truncated(str2, reinterpret_cast< const wchar_t* >(str1), len, max_size);
    }
    else
    {
        // wchar_t uses UTF-16 encoding, so convert the string from UTF-32 to UTF-16
        const std::u16string u16str = utf32_to_utf16(str1, len);
        return append_string_truncated(str2, reinterpret_cast< const wchar_t* >(u16str.c_str()), u16str.size(), max_size);
    }
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char16_t* str1, std::size_t len, std::u32string& str2, std::size_t max_size, std::locale const& loc)
{
    // char16_t and char32_t use UTF-16 and UTF-32 encodings respectively,
    // so convert the string from UTF-16 to UTF-32
    const std::u32string u32str = utf16_to_utf32(str1, len);
    return append_string_truncated(str2, u32str.c_str(), u32str.size(), max_size);
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char32_t* str1, std::size_t len, std::u16string& str2, std::size_t max_size, std::locale const& loc)
{
    // char16_t and char32_t use UTF-16 and UTF-32 encodings respectively,
    // so convert the string from UTF-32 to UTF-16
    const std::u16string u16str = utf32_to_utf16(str1, len);
    return append_string_truncated(str2, u16str.c_str(), u16str.size(), max_size);
}

#endif // !defined(BOOST_LOG_NO_CXX11_CHAR_TYPES_CODECVT)

#if defined(BOOST_WINDOWS)

//! Converts UTF-8 to UTF-16
std::wstring utf8_to_utf16(const char* str)
{
    std::size_t utf8_len = std::strlen(str);
    if (utf8_len == 0)
        return std::wstring();
    else if (BOOST_UNLIKELY(utf8_len > static_cast< std::size_t >((std::numeric_limits< int >::max)())))
        BOOST_LOG_THROW_DESCR(bad_alloc, "UTF-8 string too long");

    int len = boost::winapi::MultiByteToWideChar(boost::winapi::CP_UTF8_, boost::winapi::MB_ERR_INVALID_CHARS_, str, static_cast< int >(utf8_len), nullptr, 0);
    if (BOOST_LIKELY(len > 0))
    {
        std::wstring wstr;
        wstr.resize(len);

        len = boost::winapi::MultiByteToWideChar(boost::winapi::CP_UTF8_, boost::winapi::MB_ERR_INVALID_CHARS_, str, static_cast< int >(utf8_len), &wstr[0], len);
        if (BOOST_LIKELY(len > 0))
        {
            return wstr;
        }
    }

    const boost::winapi::DWORD_ err = boost::winapi::GetLastError();
    BOOST_LOG_THROW_DESCR_PARAMS(system_error, "Failed to convert UTF-8 to UTF-16", (err));
    BOOST_LOG_UNREACHABLE_RETURN(std::wstring());
}

//! Converts UTF-16 to UTF-8
std::string utf16_to_utf8(const wchar_t* wstr)
{
    std::size_t utf16_len = std::wcslen(wstr);
    if (utf16_len == 0)
        return std::string();
    else if (BOOST_UNLIKELY(utf16_len > static_cast< std::size_t >((std::numeric_limits< int >::max)())))
        BOOST_LOG_THROW_DESCR(bad_alloc, "UTF-16 string too long");

    int len = boost::winapi::WideCharToMultiByte(boost::winapi::CP_UTF8_, boost::winapi::WC_ERR_INVALID_CHARS_, wstr, static_cast< int >(utf16_len), nullptr, 0, nullptr, nullptr);
    if (BOOST_LIKELY(len > 0))
    {
        std::string str;
        str.resize(len);

        len = boost::winapi::WideCharToMultiByte(boost::winapi::CP_UTF8_, boost::winapi::WC_ERR_INVALID_CHARS_, wstr, static_cast< int >(utf16_len), &str[0], len, nullptr, nullptr);
        if (BOOST_LIKELY(len > 0))
        {
            return str;
        }
    }

    const boost::winapi::DWORD_ err = boost::winapi::GetLastError();
    BOOST_LOG_THROW_DESCR_PARAMS(system_error, "Failed to convert UTF-16 to UTF-8", (err));
    BOOST_LOG_UNREACHABLE_RETURN(std::string());
}

#endif // defined(BOOST_WINDOWS)

} // namespace aux

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>
