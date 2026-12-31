/*
 *          Copyright Andrey Semashev 2007 - 2026.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   util_formatting_ostream.cpp
 * \author Andrey Semashev
 * \date   26.05.2013
 *
 * \brief  This header contains tests for the formatting output stream wrapper.
 */

#define BOOST_TEST_MODULE util_formatting_ostream

#include <locale>
#include <string>
#include <iomanip>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <boost/config.hpp>
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
#include <string_view>
#endif
#include <boost/test/unit_test.hpp>
#include <boost/utility/string_view.hpp>
#include <boost/log/utility/formatting_ostream.hpp>
#include "char_definitions.hpp"

// The tests that instantiate basic_formatting_ostream with char16_t, char32_t, or char8_t character
// type are enabled only for libstdc++ 15 and above, for the following reason.
//
// Setting up a formatting stream (see basic_formatting_ostream::init_stream()) resets the fill
// character by calling std::basic_ostream::fill(), which may need the std::ctype facet of the
// stream's character type in order to widen the fill character. The C++ standard only guarantees
// the ctype facet for char and wchar_t, and no standard library provides it for char16_t,
// char32_t, and char8_t.
//
// - libstdc++ before 15 initializes the fill character lazily by calling std::basic_ios::widen(),
//   which throws std::bad_cast if the ctype facet is missing.
// - libc++ fails to compile std::basic_ios<charN_t>::widen() because it implicitly instantiates the
//   undefined std::ctype<charN_t> template.
// - libstdc++ 15 changed the fill() setter to assign the fill character directly, without calling
//   widen(), so formatting streams with charN_t character types work there.
#if defined(BOOST_LIBSTDCXX_VERSION) && (BOOST_LIBSTDCXX_VERSION >= 150000)
#   define BOOST_LOG_TEST_CHARN_T_STREAMS
#endif

#if defined(BOOST_LOG_USE_CHAR) && defined(BOOST_LOG_USE_WCHAR_T)

#define BOOST_UTF8_DECL
#define BOOST_UTF8_BEGIN_NAMESPACE namespace {
#define BOOST_UTF8_END_NAMESPACE }

#include <boost/detail/utf8_codecvt_facet.hpp>
#include <boost/detail/utf8_codecvt_facet.ipp>

#endif // defined(BOOST_LOG_USE_CHAR) && defined(BOOST_LOG_USE_WCHAR_T)

namespace logging = boost::log;

namespace {

struct unreferencable_data
{
    unsigned int m : 2;
    unsigned int n : 6;

    enum my_enum
    {
        one = 1,
        two = 2
    };

    // The following static constants don't have definitions, so they can only be used in constant expressions.
    // Trying to bind a reference to these members will result in linking errors.
    static const int x = 7;
    static const my_enum y = one;

    unreferencable_data()
    {
        m = 1;
        n = 5;
    }
};

template< typename CharT >
struct test_impl
{
    using char_type = CharT;
    using strings = test_data< char_type >;
    using string_type = std::basic_string< char_type >;
    using ostream_type = std::basic_ostringstream< char_type >;
    using formatting_ostream_type = logging::basic_formatting_ostream< char_type >;

    template< typename StringT >
    static void width_formatting()
    {
        // Check that widening works
        {
            string_type str_fmt;
            formatting_ostream_type strm_fmt(str_fmt);
            strm_fmt << strings::abc() << std::setw(8) << (StringT)strings::abcd() << strings::ABC();
            strm_fmt.flush();

            ostream_type strm_correct;
            strm_correct << strings::abc() << std::setw(8) << (StringT)strings::abcd() << strings::ABC();

            BOOST_CHECK(equal_strings(strm_fmt.str(), strm_correct.str()));
        }

        // Check that the string is not truncated
        {
            string_type str_fmt;
            formatting_ostream_type strm_fmt(str_fmt);
            strm_fmt << strings::abc() << std::setw(1) << (StringT)strings::abcd() << strings::ABC();
            strm_fmt.flush();

            ostream_type strm_correct;
            strm_correct << strings::abc() << std::setw(1) << (StringT)strings::abcd() << strings::ABC();

            BOOST_CHECK(equal_strings(strm_fmt.str(), strm_correct.str()));
        }
    }

    template< typename StringT >
    static void fill_formatting()
    {
        string_type str_fmt;
        formatting_ostream_type strm_fmt(str_fmt);
        strm_fmt << strings::abc() << std::setfill(static_cast< char_type >('x')) << std::setw(8) << (StringT)strings::abcd() << strings::ABC();
        strm_fmt.flush();

        ostream_type strm_correct;
        strm_correct << strings::abc() << std::setfill(static_cast< char_type >('x')) << std::setw(8) << (StringT)strings::abcd() << strings::ABC();

        BOOST_CHECK(equal_strings(strm_fmt.str(), strm_correct.str()));
    }

    template< typename StringT >
    static void alignment()
    {
        // Left alignment
        {
            string_type str_fmt;
            formatting_ostream_type strm_fmt(str_fmt);
            strm_fmt << strings::abc() << std::setw(8) << std::left << (StringT)strings::abcd() << strings::ABC();
            strm_fmt.flush();

            ostream_type strm_correct;
            strm_correct << strings::abc() << std::setw(8) << std::left << (StringT)strings::abcd() << strings::ABC();

            BOOST_CHECK(equal_strings(strm_fmt.str(), strm_correct.str()));
        }

        // Right alignment
        {
            string_type str_fmt;
            formatting_ostream_type strm_fmt(str_fmt);
            strm_fmt << strings::abc() << std::setw(8) << std::right << (StringT)strings::abcd() << strings::ABC();
            strm_fmt.flush();

            ostream_type strm_correct;
            strm_correct << strings::abc() << std::setw(8) << std::right << (StringT)strings::abcd() << strings::ABC();

            BOOST_CHECK(equal_strings(strm_fmt.str(), strm_correct.str()));
        }
    }

    template< typename StringT >
    static void rvalue_stream()
    {
        string_type str_fmt;
        formatting_ostream_type(str_fmt) << strings::abc() << std::setw(8) << (StringT)strings::abcd() << strings::ABC() << std::flush;

        ostream_type strm_correct;
        strm_correct << strings::abc() << std::setw(8) << (StringT)strings::abcd() << strings::ABC();

        BOOST_CHECK(equal_strings(str_fmt, strm_correct.str()));
    }

    static void output_unreferencable_data()
    {
        unreferencable_data data;
        {
            string_type str_fmt;
            formatting_ostream_type strm_fmt(str_fmt);
            strm_fmt << data.m << static_cast< char_type >(' ') << data.n << static_cast< char_type >(' ') << unreferencable_data::x << static_cast< char_type >(' ') << unreferencable_data::y;
            strm_fmt.flush();

            ostream_type strm_correct;
            strm_correct << static_cast< unsigned int >(data.m) << static_cast< char_type >(' ') << static_cast< unsigned int >(data.n) << static_cast< char_type >(' ') << static_cast< int >(unreferencable_data::x) << static_cast< char_type >(' ') << static_cast< int >(unreferencable_data::y);

            BOOST_CHECK(equal_strings(strm_fmt.str(), strm_correct.str()));
        }
        {
            string_type str_fmt;
            formatting_ostream_type(str_fmt) << data.m << static_cast< char_type >(' ') << data.n << static_cast< char_type >(' ') << unreferencable_data::x << static_cast< char_type >(' ') << unreferencable_data::y << std::flush;

            ostream_type strm_correct;
            strm_correct << static_cast< unsigned int >(data.m) << static_cast< char_type >(' ') << static_cast< unsigned int >(data.n) << static_cast< char_type >(' ') << static_cast< int >(unreferencable_data::x) << static_cast< char_type >(' ') << static_cast< int >(unreferencable_data::y);

            BOOST_CHECK(equal_strings(str_fmt, strm_correct.str()));
        }
    }
};

} // namespace

// Test support for width formatting
BOOST_AUTO_TEST_CASE_TEMPLATE(width_formatting, CharT, char_types)
{
    using test = test_impl< CharT >;
    test::template width_formatting< const CharT* >();
    test::template width_formatting< typename test::string_type >();
    test::template width_formatting< boost::basic_string_view< CharT > >();
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
    test::template width_formatting< std::basic_string_view< CharT > >();
#endif
}

// Test support for filler character setup
BOOST_AUTO_TEST_CASE_TEMPLATE(fill_formatting, CharT, char_types)
{
    using test = test_impl< CharT >;
    test::template fill_formatting< const CharT* >();
    test::template fill_formatting< typename test::string_type >();
    test::template fill_formatting< boost::basic_string_view< CharT > >();
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
    test::template fill_formatting< std::basic_string_view< CharT > >();
#endif
}

// Test support for text alignment
BOOST_AUTO_TEST_CASE_TEMPLATE(alignment, CharT, char_types)
{
    using test = test_impl< CharT >;
    test::template alignment< const CharT* >();
    test::template alignment< typename test::string_type >();
    test::template alignment< boost::basic_string_view< CharT > >();
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
    test::template alignment< std::basic_string_view< CharT > >();
#endif
}

// Test support for rvalue stream objects
BOOST_AUTO_TEST_CASE_TEMPLATE(rvalue_stream, CharT, char_types)
{
    using test = test_impl< CharT >;
    test::template rvalue_stream< const CharT* >();
    test::template rvalue_stream< typename test::string_type >();
    test::template rvalue_stream< boost::basic_string_view< CharT > >();
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
    test::template rvalue_stream< std::basic_string_view< CharT > >();
#endif
}

// Test output of data to which a reference cannot be bound
BOOST_AUTO_TEST_CASE_TEMPLATE(output_unreferencable_data, CharT, char_types)
{
    using test = test_impl< CharT >;
    test::output_unreferencable_data();
}

namespace my_namespace {

class A {};
template< typename CharT, typename TraitsT >
inline std::basic_ostream< CharT, TraitsT >& operator<< (std::basic_ostream< CharT, TraitsT >& strm, A const&)
{
    strm << "A";
    return strm;
}

class B {};
template< typename CharT, typename TraitsT >
inline std::basic_ostream< CharT, TraitsT >& operator<< (std::basic_ostream< CharT, TraitsT >& strm, B&)
{
    strm << "B";
    return strm;
}

template< typename CharT, typename TraitsT >
inline std::basic_ostream< CharT, TraitsT >& operator<< (std::basic_ostream< CharT, TraitsT >& strm, B*)
{
    strm << "B*";
    return strm;
}

template< typename CharT, typename TraitsT >
inline std::basic_ostream< CharT, TraitsT >& operator<< (std::basic_ostream< CharT, TraitsT >& strm, const B*)
{
    strm << "const B*";
    return strm;
}

class C {};
template< typename CharT, typename TraitsT >
inline std::basic_ostream< CharT, TraitsT >& operator<< (std::basic_ostream< CharT, TraitsT >& strm, C const&)
{
    strm << "C";
    return strm;
}

enum E { eee };
template< typename CharT, typename TraitsT >
inline std::basic_ostream< CharT, TraitsT >& operator<< (std::basic_ostream< CharT, TraitsT >& strm, E)
{
    strm << "E";
    return strm;
}

} // namespace my_namespace

// Test operator forwarding
BOOST_AUTO_TEST_CASE_TEMPLATE(operator_forwarding, CharT, char_types)
{
    using char_type = CharT;
    using string_type = std::basic_string< char_type >;
    using ostream_type = std::basic_ostringstream< char_type >;
    using formatting_ostream_type = logging::basic_formatting_ostream< char_type >;

    string_type str_fmt;
    formatting_ostream_type strm_fmt(str_fmt);

    const my_namespace::A a = my_namespace::A(); // const lvalue
    my_namespace::B b; // lvalue
    strm_fmt << a << b << my_namespace::C(); // rvalue
    strm_fmt << my_namespace::eee;
    strm_fmt << &b << (my_namespace::B const*)&b;
    strm_fmt.flush();

    ostream_type strm_correct;
    strm_correct << a << b << my_namespace::C() << my_namespace::eee << &b << (my_namespace::B const*)&b;

    BOOST_CHECK(equal_strings(strm_fmt.str(), strm_correct.str()));
}

namespace my_namespace2 {

class A {};
template< typename CharT, typename TraitsT, typename AllocatorT >
inline logging::basic_formatting_ostream< CharT, TraitsT, AllocatorT >& operator<< (logging::basic_formatting_ostream< CharT, TraitsT, AllocatorT >& strm, A const&)
{
    strm << "A";
    return strm;
}

class B {};
template< typename CharT, typename TraitsT, typename AllocatorT >
inline logging::basic_formatting_ostream< CharT, TraitsT, AllocatorT >& operator<< (logging::basic_formatting_ostream< CharT, TraitsT, AllocatorT >& strm, B&)
{
    strm << "B";
    return strm;
}

class C {};
template< typename CharT, typename TraitsT, typename AllocatorT >
inline logging::basic_formatting_ostream< CharT, TraitsT, AllocatorT >& operator<< (logging::basic_formatting_ostream< CharT, TraitsT, AllocatorT >& strm, C const&)
{
    strm << "C";
    return strm;
}

class D {};
template< typename CharT, typename TraitsT, typename AllocatorT >
inline logging::basic_formatting_ostream< CharT, TraitsT, AllocatorT >& operator<< (logging::basic_formatting_ostream< CharT, TraitsT, AllocatorT >& strm, D&&)
{
    strm << "D";
    return strm;
}

enum E { eee };
template< typename CharT, typename TraitsT, typename AllocatorT >
inline logging::basic_formatting_ostream< CharT, TraitsT, AllocatorT >& operator<< (logging::basic_formatting_ostream< CharT, TraitsT, AllocatorT >& strm, E)
{
    strm << "E";
    return strm;
}

} // namespace my_namespace2

// Test operator overriding
BOOST_AUTO_TEST_CASE_TEMPLATE(operator_overriding, CharT, char_types)
{
    using char_type = CharT;
    using string_type = std::basic_string< char_type >;
    using ostream_type = std::basic_ostringstream< char_type >;
    using formatting_ostream_type = logging::basic_formatting_ostream< char_type >;

    string_type str_fmt;
    formatting_ostream_type strm_fmt(str_fmt);

    const my_namespace2::A a = my_namespace2::A(); // const lvalue
    my_namespace2::B b; // lvalue
    strm_fmt << a << b << my_namespace2::C() << my_namespace2::D(); // rvalue
    strm_fmt << my_namespace2::eee;
    strm_fmt.flush();

    ostream_type strm_correct;
    strm_correct << "ABCDE";

    BOOST_CHECK(equal_strings(strm_fmt.str(), strm_correct.str()));
}

#if defined(BOOST_LOG_USE_CHAR) && defined(BOOST_LOG_USE_WCHAR_T)

namespace {

const char narrow_chars[] = "\xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82, \xd0\xbc\xd0\xb8\xd1\x80!";
const wchar_t wide_chars[] = { 0x041f, 0x0440, 0x0438, 0x0432, 0x0435, 0x0442, L',', L' ', 0x043c, 0x0438, 0x0440, L'!', 0 };

template< typename StringT >
void test_narrowing_code_conversion()
{
    std::locale loc(std::locale::classic(), new utf8_codecvt_facet());

    // Test rvalues
    {
        std::string str_fmt;
        logging::formatting_ostream strm_fmt(str_fmt);
        strm_fmt.imbue(loc);
        strm_fmt << (StringT)wide_chars;
        strm_fmt.flush();

        BOOST_CHECK(equal_strings(str_fmt, std::string(narrow_chars)));
    }
    // Test lvalues
    {
        std::string str_fmt;
        logging::formatting_ostream strm_fmt(str_fmt);
        strm_fmt.imbue(loc);
        StringT wstr = StringT(wide_chars);
        strm_fmt << wstr;
        strm_fmt.flush();

        BOOST_CHECK(equal_strings(str_fmt, std::string(narrow_chars)));
    }
    // Test const lvalues
    {
        std::string str_fmt;
        logging::formatting_ostream strm_fmt(str_fmt);
        strm_fmt.imbue(loc);
        const StringT wstr = StringT(wide_chars);
        strm_fmt << wstr;
        strm_fmt.flush();

        BOOST_CHECK(equal_strings(str_fmt, std::string(narrow_chars)));
    }
}

template< typename StringT >
void test_widening_code_conversion()
{
    std::locale loc(std::locale::classic(), new utf8_codecvt_facet());

    // Test rvalues
    {
        std::wstring str_fmt;
        logging::wformatting_ostream strm_fmt(str_fmt);
        strm_fmt.imbue(loc);
        strm_fmt << (StringT)narrow_chars;
        strm_fmt.flush();

        BOOST_CHECK(equal_strings(str_fmt, std::wstring(wide_chars)));
    }
    // Test lvalues
    {
        std::wstring str_fmt;
        logging::wformatting_ostream strm_fmt(str_fmt);
        strm_fmt.imbue(loc);
        StringT str = StringT(narrow_chars);
        strm_fmt << str;
        strm_fmt.flush();

        BOOST_CHECK(equal_strings(str_fmt, std::wstring(wide_chars)));
    }
    // Test const lvalues
    {
        std::wstring str_fmt;
        logging::wformatting_ostream strm_fmt(str_fmt);
        strm_fmt.imbue(loc);
        const StringT str = StringT(narrow_chars);
        strm_fmt << str;
        strm_fmt.flush();

        BOOST_CHECK(equal_strings(str_fmt, std::wstring(wide_chars)));
    }
}

} // namespace

// Test character code conversion
BOOST_AUTO_TEST_CASE(character_code_conversion)
{
    test_narrowing_code_conversion< const wchar_t* >();
    test_widening_code_conversion< const char* >();
    test_narrowing_code_conversion< std::wstring >();
    test_widening_code_conversion< std::string >();
    test_narrowing_code_conversion< boost::wstring_view >();
    test_widening_code_conversion< boost::string_view >();
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
    test_narrowing_code_conversion< std::wstring_view >();
    test_widening_code_conversion< std::string_view >();
#endif
}

#if !defined(BOOST_LOG_NO_CXX11_CHAR_TYPES_CODECVT)

namespace {

//! The same string as \c wide_chars, but in UTF-16 and UTF-32 encodings
const char16_t wide16_chars[] = { 0x041f, 0x0440, 0x0438, 0x0432, 0x0435, 0x0442, u',', u' ', 0x043c, 0x0438, 0x0440, u'!', 0 };
const char32_t wide32_chars[] = { 0x041f, 0x0440, 0x0438, 0x0432, 0x0435, 0x0442, U',', U' ', 0x043c, 0x0438, 0x0440, U'!', 0 };

//! A string containing a character outside the Basic Multilingual Plane, which is encoded as a surrogate pair in UTF-16
const char narrow_astral_chars[] = "a\xf0\x9d\x84\x9e!";
const char16_t wide16_astral_chars[] = { u'a', 0xD834u, 0xDD1Eu, u'!', 0 };
const char32_t wide32_astral_chars[] = { U'a', U'\U0001D11E', U'!', 0 };

//! A string containing characters in the upper part of the Basic Multilingual Plane (U+E000 - U+FFFF), which must not be confused with surrogates
const char high_bmp_chars[] = "\xef\xa0\x80\xee\x80\x80\xef\xbf\xbd";
const char16_t high_bmp_chars16[] = { 0xF800, 0xE000, 0xFFFD, 0 };
const char32_t high_bmp_chars32[] = { 0xF800, 0xE000, 0xFFFD, 0 };

//! The function compares two strings of an arbitrary character type and prints information about the first difference if they are not equal
template< typename CharT >
bool equal_char_strings(std::basic_string< CharT > const& left, std::basic_string< CharT > const& right)
{
    if (left != right)
    {
        std::cout << "Left size:  " << left.size() << "\nRight size: " << right.size() << std::endl;
        const std::size_t common_size = left.size() < right.size() ? left.size() : right.size();
        for (std::size_t i = 0; i < common_size; ++i)
        {
            if (left[i] != right[i])
            {
                std::cout << "First difference at position " << i << ": 0x" << std::hex <<
                    static_cast< unsigned int >(left[i]) << " vs 0x" <<
                    static_cast< unsigned int >(right[i]) << std::dec << std::endl;
                break;
            }
        }
        return false;
    }
    else
        return true;
}

/*!
 * Streams a string of type \a StringT constructed from \a source to a formatting stream
 * with the character type \a StreamCharT, and compares the result with \a expected.
 */
template< typename StreamCharT, typename SourceCharT, typename StringT >
void run_code_conversion_test(const SourceCharT* source, std::basic_string< StreamCharT > const& expected)
{
    using stream_type = logging::basic_formatting_ostream< StreamCharT >;
    using string_type = std::basic_string< StreamCharT >;

    std::locale loc(std::locale::classic(), new utf8_codecvt_facet());

    // Test rvalues
    {
        string_type str_fmt;
        stream_type strm_fmt(str_fmt);
        strm_fmt.imbue(loc);
        strm_fmt << (StringT)source;
        strm_fmt.flush();

        BOOST_CHECK(equal_char_strings(str_fmt, expected));
    }
    // Test lvalues
    {
        string_type str_fmt;
        stream_type strm_fmt(str_fmt);
        strm_fmt.imbue(loc);
        StringT str = StringT(source);
        strm_fmt << str;
        strm_fmt.flush();

        BOOST_CHECK(equal_char_strings(str_fmt, expected));
    }
    // Test const lvalues
    {
        string_type str_fmt;
        stream_type strm_fmt(str_fmt);
        strm_fmt.imbue(loc);
        const StringT str = StringT(source);
        strm_fmt << str;
        strm_fmt.flush();

        BOOST_CHECK(equal_char_strings(str_fmt, expected));
    }
}

} // namespace

// Test character code conversion from char16_t to char and wchar_t.
// Only basic_formatting_ostream instances with char and wchar_t character types are created here,
// so this test is enabled on all platforms.
BOOST_AUTO_TEST_CASE(character_code_conversion_char16_to_char_wchar_t)
{
    const std::string expected_narrow(narrow_chars);
    const std::string expected_narrow_astral(narrow_astral_chars);
    const std::wstring expected_wide(wide_chars);
    const std::string expected_narrow_high_bmp(high_bmp_chars);

    // char16_t to char
    run_code_conversion_test< char, char16_t, const char16_t* >(wide16_chars, expected_narrow);
    run_code_conversion_test< char, char16_t, std::u16string >(wide16_chars, expected_narrow);
    run_code_conversion_test< char, char16_t, boost::u16string_view >(wide16_chars, expected_narrow);
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
    run_code_conversion_test< char, char16_t, std::u16string_view >(wide16_chars, expected_narrow);
#endif
    // char16_t string with an astral character to char
    run_code_conversion_test< char, char16_t, const char16_t* >(wide16_astral_chars, expected_narrow_astral);
    run_code_conversion_test< char, char16_t, std::u16string >(wide16_astral_chars, expected_narrow_astral);

    // char16_t to wchar_t
    run_code_conversion_test< wchar_t, char16_t, const char16_t* >(wide16_chars, expected_wide);
    run_code_conversion_test< wchar_t, char16_t, std::u16string >(wide16_chars, expected_wide);
    run_code_conversion_test< wchar_t, char16_t, boost::u16string_view >(wide16_chars, expected_wide);
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
    run_code_conversion_test< wchar_t, char16_t, std::u16string_view >(wide16_chars, expected_wide);
#endif

    // Characters in the upper part of the Basic Multilingual Plane (U+E000 - U+FFFF) to char;
    // they must not be confused with surrogates
    run_code_conversion_test< char, char16_t, const char16_t* >(high_bmp_chars16, expected_narrow_high_bmp);
}

#if defined(BOOST_LOG_TEST_CHARN_T_STREAMS)

// Test character code conversion to char16_t.
// This test creates basic_formatting_ostream instances with char16_t character type,
// see the BOOST_LOG_TEST_CHARN_T_STREAMS comment above.
BOOST_AUTO_TEST_CASE(character_code_conversion_char16_streams)
{
    const std::u16string expected_u16(wide16_chars);
    const std::u16string expected_u16_astral(wide16_astral_chars);
    const std::u16string expected_u16_high_bmp(high_bmp_chars16);

    // char to char16_t
    run_code_conversion_test< char16_t, char, const char* >(narrow_chars, expected_u16);
    run_code_conversion_test< char16_t, char, std::string >(narrow_chars, expected_u16);
    run_code_conversion_test< char16_t, char, boost::string_view >(narrow_chars, expected_u16);
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
    run_code_conversion_test< char16_t, char, std::string_view >(narrow_chars, expected_u16);
#endif
    // char string with an astral character to char16_t
    run_code_conversion_test< char16_t, char, const char* >(narrow_astral_chars, expected_u16_astral);
    run_code_conversion_test< char16_t, char, std::string >(narrow_astral_chars, expected_u16_astral);

    // char32_t to char16_t
    run_code_conversion_test< char16_t, char32_t, const char32_t* >(wide32_chars, expected_u16);
    run_code_conversion_test< char16_t, char32_t, std::u32string >(wide32_chars, expected_u16);
    run_code_conversion_test< char16_t, char32_t, boost::u32string_view >(wide32_chars, expected_u16);
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
    run_code_conversion_test< char16_t, char32_t, std::u32string_view >(wide32_chars, expected_u16);
#endif
    // char32_t string with an astral character to char16_t
    run_code_conversion_test< char16_t, char32_t, const char32_t* >(wide32_astral_chars, expected_u16_astral);
    run_code_conversion_test< char16_t, char32_t, std::u32string >(wide32_astral_chars, expected_u16_astral);

    // Characters in the upper part of the Basic Multilingual Plane (U+E000 - U+FFFF);
    // they must not be confused with surrogates
    run_code_conversion_test< char16_t, char32_t, const char32_t* >(high_bmp_chars32, expected_u16_high_bmp);
    run_code_conversion_test< char16_t, char32_t, std::u32string >(high_bmp_chars32, expected_u16_high_bmp);
    run_code_conversion_test< char16_t, char, const char* >(high_bmp_chars, expected_u16_high_bmp);
}

#endif // defined(BOOST_LOG_TEST_CHARN_T_STREAMS)

// Test character code conversion from char32_t to char and wchar_t.
// Only basic_formatting_ostream instances with char and wchar_t character types are created here,
// so this test is enabled on all platforms.
BOOST_AUTO_TEST_CASE(character_code_conversion_char32_to_char_wchar_t)
{
    const std::string expected_narrow(narrow_chars);
    const std::string expected_narrow_astral(narrow_astral_chars);
    const std::wstring expected_wide(wide_chars);
    const std::string expected_narrow_high_bmp(high_bmp_chars);

    // char32_t to char
    run_code_conversion_test< char, char32_t, const char32_t* >(wide32_chars, expected_narrow);
    run_code_conversion_test< char, char32_t, std::u32string >(wide32_chars, expected_narrow);
    run_code_conversion_test< char, char32_t, boost::u32string_view >(wide32_chars, expected_narrow);
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
    run_code_conversion_test< char, char32_t, std::u32string_view >(wide32_chars, expected_narrow);
#endif
    // char32_t string with an astral character to char
    run_code_conversion_test< char, char32_t, const char32_t* >(wide32_astral_chars, expected_narrow_astral);
    run_code_conversion_test< char, char32_t, std::u32string >(wide32_astral_chars, expected_narrow_astral);

    // char32_t to wchar_t
    run_code_conversion_test< wchar_t, char32_t, const char32_t* >(wide32_chars, expected_wide);
    run_code_conversion_test< wchar_t, char32_t, std::u32string >(wide32_chars, expected_wide);
    run_code_conversion_test< wchar_t, char32_t, boost::u32string_view >(wide32_chars, expected_wide);
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
    run_code_conversion_test< wchar_t, char32_t, std::u32string_view >(wide32_chars, expected_wide);
#endif

    // Characters in the upper part of the Basic Multilingual Plane (U+E000 - U+FFFF) to char;
    // they must not be confused with surrogates
    run_code_conversion_test< char, char32_t, const char32_t* >(high_bmp_chars32, expected_narrow_high_bmp);
}

#if defined(BOOST_LOG_TEST_CHARN_T_STREAMS)

// Test character code conversion to char32_t.
// This test creates basic_formatting_ostream instances with char32_t character type,
// see the BOOST_LOG_TEST_CHARN_T_STREAMS comment above.
BOOST_AUTO_TEST_CASE(character_code_conversion_char32_streams)
{
    const std::u32string expected_u32(wide32_chars);
    const std::u32string expected_u32_astral(wide32_astral_chars);
    const std::u32string expected_u32_high_bmp(high_bmp_chars32);

    // char to char32_t
    run_code_conversion_test< char32_t, char, const char* >(narrow_chars, expected_u32);
    run_code_conversion_test< char32_t, char, std::string >(narrow_chars, expected_u32);
    run_code_conversion_test< char32_t, char, boost::string_view >(narrow_chars, expected_u32);
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
    run_code_conversion_test< char32_t, char, std::string_view >(narrow_chars, expected_u32);
#endif
    // char string with an astral character to char32_t
    run_code_conversion_test< char32_t, char, const char* >(narrow_astral_chars, expected_u32_astral);
    run_code_conversion_test< char32_t, char, std::string >(narrow_astral_chars, expected_u32_astral);

    // char16_t to char32_t
    run_code_conversion_test< char32_t, char16_t, const char16_t* >(wide16_chars, expected_u32);
    run_code_conversion_test< char32_t, char16_t, std::u16string >(wide16_chars, expected_u32);
    run_code_conversion_test< char32_t, char16_t, boost::u16string_view >(wide16_chars, expected_u32);
#if !defined(BOOST_NO_CXX17_HDR_STRING_VIEW)
    run_code_conversion_test< char32_t, char16_t, std::u16string_view >(wide16_chars, expected_u32);
#endif
    // char16_t string with an astral character to char32_t
    run_code_conversion_test< char32_t, char16_t, const char16_t* >(wide16_astral_chars, expected_u32_astral);
    run_code_conversion_test< char32_t, char16_t, std::u16string >(wide16_astral_chars, expected_u32_astral);

    // Characters in the upper part of the Basic Multilingual Plane (U+E000 - U+FFFF);
    // they must not be confused with surrogates
    run_code_conversion_test< char32_t, char16_t, const char16_t* >(high_bmp_chars16, expected_u32_high_bmp);
    run_code_conversion_test< char32_t, char16_t, std::u16string >(high_bmp_chars16, expected_u32_high_bmp);
    run_code_conversion_test< char32_t, char, const char* >(high_bmp_chars, expected_u32_high_bmp);
}

#endif // defined(BOOST_LOG_TEST_CHARN_T_STREAMS)

#endif // !defined(BOOST_LOG_NO_CXX11_CHAR_TYPES_CODECVT)

#if !defined(BOOST_LOG_NO_CXX20_CHAR8_T_CODECVT)

namespace {

// Note: \x escapes are not used in the u8 literals below, because escapes with values above 0x7F
// are interpreted differently by different compilers in u8 literals: e.g. u8"\xd0" is encoded as
// the two octets C3 90 (the UTF-8 encoding of the character U+00D0) by some compilers (MSVC),
// whereas other compilers (GCC, Clang) emit the single raw octet D0. The \u and \U escapes
// unambiguously denote code points and are consistently encoded as UTF-8 by all compilers.

//! The same string as \c narrow_chars, but in char8_t (UTF-8) encoding
const char8_t narrow8_chars[] = u8"\u041F\u0440\u0438\u0432\u0435\u0442, \u043C\u0438\u0440!";

//! A string containing a character outside the Basic Multilingual Plane, encoded in UTF-8
const char8_t narrow8_astral_chars[] = u8"a\U0001D11E!";

//! The same string as \c high_bmp_chars, but in char8_t (UTF-8) encoding
const char8_t high_bmp_chars8[] = u8"\uF800\uE000\uFFFD";

} // namespace

// Test character code conversion from char8_t to char and wchar_t.
// Only basic_formatting_ostream instances with char and wchar_t character types are created here,
// so this test is enabled on all platforms.
BOOST_AUTO_TEST_CASE(character_code_conversion_char8_to_char_wchar_t)
{
    const std::string expected_narrow(narrow_chars);
    const std::string expected_narrow_astral(narrow_astral_chars);
    const std::wstring expected_wide(wide_chars);

    // char8_t to char
    run_code_conversion_test< char, char8_t, const char8_t* >(narrow8_chars, expected_narrow);
    run_code_conversion_test< char, char8_t, std::u8string >(narrow8_chars, expected_narrow);
    run_code_conversion_test< char, char8_t, std::u8string_view >(narrow8_chars, expected_narrow);
    // char8_t string with an astral character to char
    run_code_conversion_test< char, char8_t, const char8_t* >(narrow8_astral_chars, expected_narrow_astral);
    run_code_conversion_test< char, char8_t, std::u8string >(narrow8_astral_chars, expected_narrow_astral);

    // char8_t to wchar_t
    run_code_conversion_test< wchar_t, char8_t, const char8_t* >(narrow8_chars, expected_wide);
    run_code_conversion_test< wchar_t, char8_t, std::u8string >(narrow8_chars, expected_wide);
    run_code_conversion_test< wchar_t, char8_t, std::u8string_view >(narrow8_chars, expected_wide);
}

#if defined(BOOST_LOG_TEST_CHARN_T_STREAMS)

// Test character code conversion to char8_t and between char8_t and char16_t/char32_t.
// These tests create basic_formatting_ostream instances with char8_t, char16_t, or char32_t
// character type, see the BOOST_LOG_TEST_CHARN_T_STREAMS comment above.
BOOST_AUTO_TEST_CASE(character_code_conversion_char8_streams)
{
    const std::u8string expected_u8(narrow8_chars);
    const std::u8string expected_u8_astral(narrow8_astral_chars);
    const std::u16string expected_u16(wide16_chars);
    const std::u16string expected_u16_astral(wide16_astral_chars);
    const std::u32string expected_u32(wide32_chars);
    const std::u32string expected_u32_astral(wide32_astral_chars);
    const std::u8string expected_u8_high_bmp(high_bmp_chars8);
    const std::u16string expected_u16_high_bmp(high_bmp_chars16);
    const std::u32string expected_u32_high_bmp(high_bmp_chars32);

    // char to char8_t
    run_code_conversion_test< char8_t, char, const char* >(narrow_chars, expected_u8);
    run_code_conversion_test< char8_t, char, std::string >(narrow_chars, expected_u8);
    run_code_conversion_test< char8_t, char, boost::string_view >(narrow_chars, expected_u8);
    run_code_conversion_test< char8_t, char, std::string_view >(narrow_chars, expected_u8);
    // char string with an astral character to char8_t
    run_code_conversion_test< char8_t, char, const char* >(narrow_astral_chars, expected_u8_astral);
    run_code_conversion_test< char8_t, char, std::string >(narrow_astral_chars, expected_u8_astral);

    // wchar_t to char8_t
    run_code_conversion_test< char8_t, wchar_t, const wchar_t* >(wide_chars, expected_u8);
    run_code_conversion_test< char8_t, wchar_t, std::wstring >(wide_chars, expected_u8);
    run_code_conversion_test< char8_t, wchar_t, boost::wstring_view >(wide_chars, expected_u8);
    run_code_conversion_test< char8_t, wchar_t, std::wstring_view >(wide_chars, expected_u8);

    // char8_t to char16_t
    run_code_conversion_test< char16_t, char8_t, const char8_t* >(narrow8_chars, expected_u16);
    run_code_conversion_test< char16_t, char8_t, std::u8string >(narrow8_chars, expected_u16);
    run_code_conversion_test< char16_t, char8_t, std::u8string_view >(narrow8_chars, expected_u16);
    // char8_t string with an astral character to char16_t
    run_code_conversion_test< char16_t, char8_t, const char8_t* >(narrow8_astral_chars, expected_u16_astral);
    run_code_conversion_test< char16_t, char8_t, std::u8string >(narrow8_astral_chars, expected_u16_astral);

    // char16_t to char8_t
    run_code_conversion_test< char8_t, char16_t, const char16_t* >(wide16_chars, expected_u8);
    run_code_conversion_test< char8_t, char16_t, std::u16string >(wide16_chars, expected_u8);
    run_code_conversion_test< char8_t, char16_t, boost::u16string_view >(wide16_chars, expected_u8);
    run_code_conversion_test< char8_t, char16_t, std::u16string_view >(wide16_chars, expected_u8);
    // char16_t string with an astral character to char8_t
    run_code_conversion_test< char8_t, char16_t, const char16_t* >(wide16_astral_chars, expected_u8_astral);
    run_code_conversion_test< char8_t, char16_t, std::u16string >(wide16_astral_chars, expected_u8_astral);

    // char8_t to char32_t
    run_code_conversion_test< char32_t, char8_t, const char8_t* >(narrow8_chars, expected_u32);
    run_code_conversion_test< char32_t, char8_t, std::u8string >(narrow8_chars, expected_u32);
    run_code_conversion_test< char32_t, char8_t, std::u8string_view >(narrow8_chars, expected_u32);
    // char8_t string with an astral character to char32_t
    run_code_conversion_test< char32_t, char8_t, const char8_t* >(narrow8_astral_chars, expected_u32_astral);
    run_code_conversion_test< char32_t, char8_t, std::u8string >(narrow8_astral_chars, expected_u32_astral);

    // char32_t to char8_t
    run_code_conversion_test< char8_t, char32_t, const char32_t* >(wide32_chars, expected_u8);
    run_code_conversion_test< char8_t, char32_t, std::u32string >(wide32_chars, expected_u8);
    run_code_conversion_test< char8_t, char32_t, boost::u32string_view >(wide32_chars, expected_u8);
    run_code_conversion_test< char8_t, char32_t, std::u32string_view >(wide32_chars, expected_u8);
    // char32_t string with an astral character to char8_t
    run_code_conversion_test< char8_t, char32_t, const char32_t* >(wide32_astral_chars, expected_u8_astral);
    run_code_conversion_test< char8_t, char32_t, std::u32string >(wide32_astral_chars, expected_u8_astral);

    // Characters in the upper part of the Basic Multilingual Plane (U+E000 - U+FFFF);
    // they must not be confused with surrogates
    run_code_conversion_test< char16_t, char8_t, const char8_t* >(high_bmp_chars8, expected_u16_high_bmp);
    run_code_conversion_test< char16_t, char8_t, std::u8string >(high_bmp_chars8, expected_u16_high_bmp);
    run_code_conversion_test< char32_t, char8_t, const char8_t* >(high_bmp_chars8, expected_u32_high_bmp);
    run_code_conversion_test< char32_t, char8_t, std::u8string >(high_bmp_chars8, expected_u32_high_bmp);
    run_code_conversion_test< char8_t, char16_t, const char16_t* >(high_bmp_chars16, expected_u8_high_bmp);
    run_code_conversion_test< char8_t, char16_t, std::u16string >(high_bmp_chars16, expected_u8_high_bmp);
    run_code_conversion_test< char8_t, char32_t, const char32_t* >(high_bmp_chars32, expected_u8_high_bmp);
    run_code_conversion_test< char8_t, char32_t, std::u32string >(high_bmp_chars32, expected_u8_high_bmp);
}

#endif // defined(BOOST_LOG_TEST_CHARN_T_STREAMS)

#endif // !defined(BOOST_LOG_NO_CXX20_CHAR8_T_CODECVT)

#endif
