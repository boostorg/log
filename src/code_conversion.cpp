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
#include <type_traits>
#include <boost/log/exceptions.hpp>
#include <boost/log/detail/code_conversion.hpp>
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

namespace {

/*!
 * \brief Decodes the next character from a UTF-8 string.
 *
 * \param p On input, the pointer to the first character to decode; on output, advanced by the number of bytes read.
 * \param end The pointer past the end of the string.
 *
 * The function throws a \c conversion_error exception if the input string is not a valid UTF-8 string.
 */
inline char32_t decode_utf8(const unsigned char*& p, const unsigned char* end)
{
    const unsigned char c = static_cast< unsigned char >(*p);
    char32_t c32;
    if (c < 0x80u)
    {
        // Single-byte sequence (ASCII character)
        c32 = c;
        ++p;
    }
    else if (BOOST_UNLIKELY(c < 0xC0u))
    {
        // Unexpected continuation byte
        BOOST_LOG_THROW_DESCR(conversion_error, "Unexpected continuation byte in UTF-8 string");
    }
    else if (BOOST_UNLIKELY(c < 0xC2u))
    {
        // 0xC0 and 0xC1 are overlong encodings of ASCII characters
        BOOST_LOG_THROW_DESCR(conversion_error, "Overlong encoding in UTF-8 string");
    }
    else if (c < 0xE0u)
    {
        // Two-byte sequence (0xC2 - 0xDF)
        if (BOOST_UNLIKELY(end - p < 2))
            BOOST_LOG_THROW_DESCR(conversion_error, "Truncated character in UTF-8 string");

        const unsigned char c2 = static_cast< unsigned char >(p[1]);
        if (BOOST_UNLIKELY((c2 & 0xC0u) != 0x80u))
            BOOST_LOG_THROW_DESCR(conversion_error, "Invalid continuation byte in UTF-8 string");

        c32 = static_cast< char32_t >((c & 0x1Fu) << 6u | (c2 & 0x3Fu));
        p += 2;
    }
    else if (c < 0xF0u)
    {
        // Three-byte sequence (0xE0 - 0xEF)
        if (BOOST_UNLIKELY(end - p < 3))
            BOOST_LOG_THROW_DESCR(conversion_error, "Truncated character in UTF-8 string");

        const unsigned char c2 = static_cast< unsigned char >(p[1]);
        const unsigned char c3 = static_cast< unsigned char >(p[2]);
        if (BOOST_UNLIKELY((c2 & 0xC0u) != 0x80u || (c3 & 0xC0u) != 0x80u))
            BOOST_LOG_THROW_DESCR(conversion_error, "Invalid continuation byte in UTF-8 string");

        if (BOOST_UNLIKELY(c == 0xE0u && c2 < 0xA0u))
            BOOST_LOG_THROW_DESCR(conversion_error, "Overlong encoding in UTF-8 string");

        c32 = static_cast< char32_t >((c & 0x0Fu) << 12u | (c2 & 0x3Fu) << 6u | (c3 & 0x3Fu));
        p += 3;
    }
    else if (BOOST_LIKELY(c <= 0xF4u))
    {
        // Four-byte sequence (0xF0 - 0xF4)
        if (BOOST_UNLIKELY(end - p < 4))
            BOOST_LOG_THROW_DESCR(conversion_error, "Truncated character in UTF-8 string");

        const unsigned char c2 = static_cast< unsigned char >(p[1]);
        const unsigned char c3 = static_cast< unsigned char >(p[2]);
        const unsigned char c4 = static_cast< unsigned char >(p[3]);
        if (BOOST_UNLIKELY((c2 & 0xC0u) != 0x80u || (c3 & 0xC0u) != 0x80u || (c4 & 0xC0u) != 0x80u))
            BOOST_LOG_THROW_DESCR(conversion_error, "Invalid continuation byte in UTF-8 string");

        if (BOOST_UNLIKELY(c == 0xF0u && c2 < 0x90u))
            BOOST_LOG_THROW_DESCR(conversion_error, "Overlong encoding in UTF-8 string");

        c32 = static_cast< char32_t >((c & 0x07u) << 18u | (c2 & 0x3Fu) << 12u | (c3 & 0x3Fu) << 6u | (c4 & 0x3Fu));
        p += 4;
    }
    else
    {
        // Invalid leading byte
        BOOST_LOG_THROW_DESCR(conversion_error, "Invalid leading byte in UTF-8 string");
    }

    if (BOOST_UNLIKELY(c32 > 0x10FFFFu || (c32 - 0xD800u) <= 0x7FFu))
        BOOST_LOG_THROW_DESCR(conversion_error, "Invalid code point in UTF-8 string");

    return c32;
}

/*!
 * \brief Encodes a character as UTF-8.
 *
 * \param c32 The character to encode.
 * \param p On input, the pointer to the output buffer; on output, advanced by the number of bytes written.
 *
 * The output buffer must be able to accommodate at least 4 bytes.
 * The function throws a \c conversion_error exception if the character is not a valid Unicode code point.
 */
inline void encode_utf8(char32_t c32, unsigned char*& p)
{
    // The surrogate range [0xD800, 0xDFFF] is checked with the unsigned wraparound range check
    // instead of a mask check, because a mask check would also match valid non-BMP code points
    // whose lower bits match the surrogate pattern, such as 0x1D800
    if (BOOST_UNLIKELY((c32 - 0xD800u) <= 0x7FFu))
        BOOST_LOG_THROW_DESCR(conversion_error, "Surrogate code point in UTF-32 string");

    if (BOOST_UNLIKELY(c32 > 0x10FFFFu))
        BOOST_LOG_THROW_DESCR(conversion_error, "Invalid code point in UTF-32 string");

    // Encode the code point as UTF-8
    if (c32 < 0x80u)
    {
        *p++ = static_cast< unsigned char >(c32);
    }
    else if (c32 < 0x800u)
    {
        *p++ = static_cast< unsigned char >(0xC0u | (c32 >> 6u));
        *p++ = static_cast< unsigned char >(0x80u | (c32 & 0x3Fu));
    }
    else if (c32 < 0x10000u)
    {
        *p++ = static_cast< unsigned char >(0xE0u | (c32 >> 12u));
        *p++ = static_cast< unsigned char >(0x80u | ((c32 >> 6u) & 0x3Fu));
        *p++ = static_cast< unsigned char >(0x80u | (c32 & 0x3Fu));
    }
    else
    {
        *p++ = static_cast< unsigned char >(0xF0u | (c32 >> 18u));
        *p++ = static_cast< unsigned char >(0x80u | ((c32 >> 12u) & 0x3Fu));
        *p++ = static_cast< unsigned char >(0x80u | ((c32 >> 6u) & 0x3Fu));
        *p++ = static_cast< unsigned char >(0x80u | (c32 & 0x3Fu));
    }
}

/*!
 * \brief Decodes the next character from a UTF-16 string.
 *
 * \param p On input, the pointer to the first character to decode; on output, advanced by the number of code units read.
 * \param end The pointer past the end of the string.
 *
 * The function throws a \c conversion_error exception if the input string is not a valid UTF-16 string.
 */
inline char32_t decode_utf16(const char16_t*& p, const char16_t* end)
{
    const char16_t c = *p;
    char32_t c32 = static_cast< char32_t >(c);
    if ((c & 0xFC00u) == 0xD800u)
    {
        // This is a leading surrogate, which must be followed by a trailing surrogate
        ++p;
        if (BOOST_UNLIKELY(p == end))
            BOOST_LOG_THROW_DESCR(conversion_error, "Truncated surrogate pair in UTF-16 string");

        const char16_t c2 = *p;
        if (BOOST_UNLIKELY((c2 & 0xFC00u) != 0xDC00u))
            BOOST_LOG_THROW_DESCR(conversion_error, "Invalid surrogate pair in UTF-16 string");

        c32 = static_cast< char32_t >(0x10000u + ((c - 0xD800u) << 10u) + (c2 - 0xDC00u));
        ++p;
    }
    else if (BOOST_UNLIKELY((c & 0xFC00u) == 0xDC00u))
    {
        // This is a trailing surrogate, which must be preceded by a leading surrogate
        BOOST_LOG_THROW_DESCR(conversion_error, "Unexpected trailing surrogate in UTF-16 string");
    }
    else
    {
        ++p;
    }

    return c32;
}

/*!
 * \brief Encodes a character as UTF-16.
 *
 * \param c32 The character to encode.
 * \param p On input, the pointer to the output buffer; on output, advanced by the number of code units written.
 *
 * The output buffer must be able to accommodate at least 2 code units.
 * The function throws a \c conversion_error exception if the character is not a valid Unicode code point.
 */
inline void encode_utf16(char32_t c32, char16_t*& p)
{
    if (c32 <= 0xFFFFu)
    {
        // The surrogate range [0xD800, 0xDFFF] is checked with the unsigned wraparound range check,
        // so that the valid characters above the surrogate range, up to 0xFFFF, are not rejected
        if (BOOST_UNLIKELY((c32 - 0xD800u) <= 0x7FFu))
            BOOST_LOG_THROW_DESCR(conversion_error, "Surrogate code point in UTF-32 string");

        *p++ = static_cast< char16_t >(c32);
    }
    else
    {
        if (BOOST_UNLIKELY(c32 > 0x10FFFFu))
            BOOST_LOG_THROW_DESCR(conversion_error, "Invalid code point in UTF-32 string");

        *p++ = static_cast< char16_t >(0xD800u + ((c32 - 0x10000u) >> 10u));
        *p++ = static_cast< char16_t >(0xDC00u + (c32 & 0x3FFu));
    }
}

/*!
 * Converts a UTF-8 string to UTF-16.
 *
 * \param str The pointer to the source string of the \a CharT character type.
 * \param len The length of the source string in characters.
 *
 * The conversion is performed by decoding each character from UTF-8 to UTF-32 and encoding it to UTF-16.
 * The function throws a \c conversion_error exception if the input string is not a valid UTF-8 string.
 */
template< typename OutputCharT, typename InputCharT >
typename std::enable_if<
    sizeof(OutputCharT) == 2u && sizeof(InputCharT) == 1u,
    std::basic_string< OutputCharT >
>::type utf8_to_utf16(const InputCharT* str, std::size_t len)
{
    std::basic_string< OutputCharT > res;
    res.reserve(len);
    const unsigned char* p = reinterpret_cast< const unsigned char* >(str);
    const unsigned char* end = p + len;
    while (p != end)
    {
        const char32_t c32 = decode_utf8(p, end);
        char16_t buf[2];
        char16_t* q = buf;
        encode_utf16(c32, q);
        res.append(reinterpret_cast< const OutputCharT* >(buf), static_cast< typename std::basic_string< OutputCharT >::size_type >(q - buf));
    }

    return res;
}

/*!
 * Converts a UTF-16 string to UTF-8.
 *
 * \param str The pointer to the source UTF-16 string.
 * \param len The length of the source string in characters.
 *
 * The conversion is performed by decoding each character from UTF-16 to UTF-32 and encoding it to UTF-8.
 * The function throws a \c conversion_error exception if the input string is not a valid UTF-16 string.
 */
template< typename OutputCharT, typename InputCharT >
typename std::enable_if<
    sizeof(OutputCharT) == 1u && sizeof(InputCharT) == 2u,
    std::basic_string< OutputCharT >
>::type utf16_to_utf8(const InputCharT* str, std::size_t len)
{
    std::basic_string< OutputCharT > res;
    res.reserve(len);
    const char16_t* p = reinterpret_cast< const char16_t* >(str);
    const char16_t* end = p + len;
    while (p != end)
    {
        const char32_t c32 = decode_utf16(p, end);
        unsigned char buf[4];
        unsigned char* q = buf;
        encode_utf8(c32, q);
        res.append(reinterpret_cast< const OutputCharT* >(buf), static_cast< typename std::basic_string< OutputCharT >::size_type >(q - buf));
    }

    return res;
}

} // namespace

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
    const char16_t* p = str;
    const char16_t* end = p + len;
    while (p != end)
        res.push_back(decode_utf16(p, end));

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
    const char32_t* p = str;
    const char32_t* end = p + len;
    while (p != end)
    {
        const char32_t c32 = *p++;
        char16_t buf[2];
        char16_t* q = buf;
        encode_utf16(c32, q);
        res.append(buf, static_cast< std::u16string::size_type >(q - buf));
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

#if !defined(BOOST_LOG_NO_CXX20_CHAR8_T_CODECVT)

namespace {

/*!
 * Converts a UTF-8 string to UTF-32.
 *
 * \param str The pointer to the source char8_t string.
 * \param len The length of the source string in characters.
 *
 * The function throws a \c conversion_error exception if the input string is not a valid UTF-8 string.
 */
std::u32string utf8_to_utf32(const char8_t* str, std::size_t len)
{
    std::u32string res;
    res.reserve(len);
    const unsigned char* p = reinterpret_cast< const unsigned char* >(str);
    const unsigned char* end = p + len;
    while (p != end)
        res.push_back(decode_utf8(p, end));

    return res;
}

/*!
 * Converts a UTF-32 string to UTF-8.
 *
 * \param str The pointer to the source char32_t string.
 * \param len The length of the source string in characters.
 *
 * The function throws a \c conversion_error exception if the input string contains invalid code points.
 */
std::u8string utf32_to_utf8(const char32_t* str, std::size_t len)
{
    std::u8string res;
    res.reserve(len);
    const char32_t* p = str;
    const char32_t* end = p + len;
    while (p != end)
    {
        const char32_t c32 = *p++;
        unsigned char buf[4];
        unsigned char* q = buf;
        encode_utf8(c32, q);
        res.append(reinterpret_cast< const char8_t* >(buf), static_cast< std::u8string::size_type >(q - buf));
    }

    return res;
}

} // namespace

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char8_t* str1, std::size_t len, std::string& str2, std::size_t max_size, std::locale const& loc)
{
    // char8_t uses UTF-8 encoding, so convert the string to wchar_t first,
    // and then to char using the locale facet
    std::wstring wstr;
    code_convert_impl(str1, len, wstr, wstr.max_size(), loc);
    std::codecvt< wchar_t, char, std::mbstate_t > const& fac = std::use_facet< std::codecvt< wchar_t, char, std::mbstate_t > >(loc);
    const std::size_t size_left = str2.size() < max_size ? max_size - str2.size() : static_cast< std::size_t >(0u);
    return code_convert(wstr.c_str(), wstr.c_str() + wstr.size(), str2, size_left, fac) == wstr.size();
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char* str1, std::size_t len, std::u8string& str2, std::size_t max_size, std::locale const& loc)
{
    // char8_t uses UTF-8 encoding, so convert the string to wchar_t first,
    // and then to char8_t
    std::wstring wstr;
    code_convert(str1, str1 + len, wstr, wstr.max_size(), std::use_facet< std::codecvt< wchar_t, char, std::mbstate_t > >(loc));
    return code_convert_impl(wstr.c_str(), wstr.size(), str2, max_size, loc);
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char8_t* str1, std::size_t len, std::wstring& str2, std::size_t max_size, std::locale const& loc)
{
    BOOST_IF_CONSTEXPR (sizeof(wchar_t) == sizeof(char16_t))
    {
        // wchar_t uses UTF-16 encoding, so convert the string from UTF-8 to UTF-16 first
        // and reuse the char16_t -> wchar_t conversion
        const std::u16string u16str = utf8_to_utf16< char16_t >(str1, len);
        return code_convert_impl(u16str.c_str(), u16str.size(), str2, max_size, loc);
    }
    else
    {
        // wchar_t uses UTF-32 encoding, so convert the string from UTF-8 to UTF-32
        // and reuse the char32_t -> wchar_t conversion
        const std::u32string u32str = aux::utf8_to_utf32(str1, len);
        return code_convert_impl(u32str.c_str(), u32str.size(), str2, max_size, loc);
    }
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const wchar_t* str1, std::size_t len, std::u8string& str2, std::size_t max_size, std::locale const& loc)
{
    BOOST_IF_CONSTEXPR (sizeof(wchar_t) == sizeof(char16_t))
    {
        // wchar_t uses UTF-16 encoding, so reuse the char16_t -> char8_t conversion
        return code_convert_impl(reinterpret_cast< const char16_t* >(str1), len, str2, max_size, loc);
    }
    else
    {
        // wchar_t uses UTF-32 encoding, so reuse the char32_t -> char8_t conversion
        return code_convert_impl(reinterpret_cast< const char32_t* >(str1), len, str2, max_size, loc);
    }
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char8_t* str1, std::size_t len, std::u16string& str2, std::size_t max_size, std::locale const& loc)
{
    // char8_t uses UTF-8 encoding and char16_t uses UTF-16 encoding,
    // so convert the string from UTF-8 to UTF-16
    const std::u16string u16str = utf8_to_utf16< char16_t >(str1, len);
    return append_string_truncated(str2, u16str.c_str(), u16str.size(), max_size);
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char8_t* str1, std::size_t len, std::u32string& str2, std::size_t max_size, std::locale const& loc)
{
    // char8_t uses UTF-8 encoding and char32_t uses UTF-32 encoding,
    // so convert the string from UTF-8 to UTF-32
    const std::u32string u32str = utf8_to_utf32(str1, len);
    return append_string_truncated(str2, u32str.c_str(), u32str.size(), max_size);
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char16_t* str1, std::size_t len, std::u8string& str2, std::size_t max_size, std::locale const& loc)
{
    // char16_t uses UTF-16 encoding and char8_t uses UTF-8 encoding,
    // so convert the string from UTF-16 to UTF-8
    const std::u8string u8str = utf16_to_utf8< char8_t >(str1, len);
    return append_string_truncated(str2, u8str.c_str(), u8str.size(), max_size);
}

//! The function converts one string to the character type of another
BOOST_LOG_API bool code_convert_impl(const char32_t* str1, std::size_t len, std::u8string& str2, std::size_t max_size, std::locale const& loc)
{
    // char32_t uses UTF-32 encoding and char8_t uses UTF-8 encoding,
    // so convert the string from UTF-32 to UTF-8
    const std::u8string u8str = utf32_to_utf8(str1, len);
    return append_string_truncated(str2, u8str.c_str(), u8str.size(), max_size);
}

#endif // !defined(BOOST_LOG_NO_CXX20_CHAR8_T_CODECVT)

#if defined(BOOST_WINDOWS)

//! Converts UTF-8 to UTF-16
std::wstring utf8_to_utf16(const char* str, std::size_t size)
{
    return utf8_to_utf16< wchar_t >(str, size);
}

//! Converts UTF-16 to UTF-8
std::string utf16_to_utf8(const wchar_t* wstr, std::size_t size)
{
    return utf16_to_utf8< char >(wstr, size);
}

#endif // defined(BOOST_WINDOWS)

} // namespace aux

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>
