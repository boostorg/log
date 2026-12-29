/*
 *             Copyright Andrey Semashev 2026.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   sink_text_ostream_backend.cpp
 * \author Andrey Semashev
 * \date   29.12.2026
 *
 * \brief  This header contains tests for the \c basic_text_ostream_backend class.
 */

#define BOOST_TEST_MODULE sink_text_ostream_backend

#include <string>
#include <sstream>
#include <boost/smart_ptr/make_shared.hpp>
#include <boost/test/unit_test.hpp>
#include <boost/log/keywords/auto_flush.hpp>
#include <boost/log/keywords/auto_newline_mode.hpp>
#include <boost/log/sinks/auto_newline_mode.hpp>
#include <boost/log/sinks/text_ostream_backend.hpp>
#include "char_definitions.hpp"
#include "make_record.hpp"

namespace logging = boost::log;
namespace sinks = logging::sinks;
namespace keywords = logging::keywords;

namespace {

//! A string-based stream buffer that counts calls to its sync() method.
template< typename CharT >
class counting_stringbuf :
    public std::basic_stringbuf< CharT >
{
public:
    counting_stringbuf() : m_flush_count(0)
    {
    }

    int sync() override
    {
        ++m_flush_count;
        return 0;
    }

    unsigned int get_flush_count() const noexcept
    {
        return m_flush_count;
    }

private:
    unsigned int m_flush_count;
};

//! A string-based output stream that counts calls to the underlying stream buffer sync() method.
template< typename CharT >
class counting_string_stream :
    public counting_stringbuf< CharT >,
    public std::basic_ostream< CharT >
{
public:
    using base_type = std::basic_ostream< CharT >;

    // The base classes are initialized in the declaration order, so the stream buffer
    // is fully constructed before its address is passed to the stream base class.
    counting_string_stream() :
        base_type(static_cast< counting_stringbuf< CharT >* >(this))
    {
    }
};

} // namespace

// The test verifies that consume() writes messages to all attached streams.
BOOST_AUTO_TEST_CASE_TEMPLATE(consume, CharT, char_types)
{
    using backend_type = sinks::basic_text_ostream_backend< CharT >;
    using string_type = typename backend_type::string_type;
    using counting_stream_type = counting_string_stream< CharT >;
    using counting_stream_ptr = boost::shared_ptr< counting_stream_type >;
    using data = test_data< CharT >;
    using record_view = logging::record_view;

    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    backend_type backend;

    // Consuming without attached streams has no effect.
    backend.consume(rec, data::abc());
    backend.flush();

    counting_stream_ptr strm1 = boost::make_shared< counting_stream_type >();
    counting_stream_ptr strm2 = boost::make_shared< counting_stream_type >();
    backend.add_stream(strm1);

    // Adding the same stream twice has no effect.
    backend.add_stream(strm1);
    backend.add_stream(strm2);

    const CharT newline = static_cast< CharT >('\n');
    string_type expected(data::abc());
    expected += newline;

    backend.consume(rec, data::abc());
    BOOST_CHECK(equal_strings(strm1->str(), expected));
    BOOST_CHECK(equal_strings(strm2->str(), expected));

    // A message that already ends with a newline is not changed.
    string_type message(data::abc());
    message += newline;
    backend.consume(rec, message);
    BOOST_CHECK(equal_strings(strm1->str(), expected + message));
    BOOST_CHECK(equal_strings(strm2->str(), expected + message));

    // An empty message still gets a trailing newline in the default mode.
    string_type empty_message;
    string_type expected_empty;
    expected_empty += newline;
    backend.consume(rec, empty_message);
    BOOST_CHECK(equal_strings(strm1->str(), expected + message + expected_empty));
    BOOST_CHECK(equal_strings(strm2->str(), expected + message + expected_empty));
}

// The test verifies all automatic newline insertion modes.
BOOST_AUTO_TEST_CASE_TEMPLATE(auto_newline_mode, CharT, char_types)
{
    using backend_type = sinks::basic_text_ostream_backend< CharT >;
    using string_type = typename backend_type::string_type;
    using counting_stream_type = counting_string_stream< CharT >;
    using counting_stream_ptr = boost::shared_ptr< counting_stream_type >;
    using data = test_data< CharT >;
    using record_view = logging::record_view;

    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    const CharT newline = static_cast< CharT >('\n');
    string_type message(data::abc());
    string_type message_with_newline(message);
    message_with_newline += newline;
    string_type empty_message;

    {
        backend_type backend;
        counting_stream_ptr strm = boost::make_shared< counting_stream_type >();
        backend.set_auto_newline_mode(sinks::disabled_auto_newline);
        backend.add_stream(strm);

        backend.consume(rec, message);
        backend.consume(rec, message_with_newline);
        backend.consume(rec, empty_message);

        BOOST_CHECK(equal_strings(strm->str(), message + message_with_newline + empty_message));
    }
    {
        backend_type backend;
        counting_stream_ptr strm = boost::make_shared< counting_stream_type >();
        backend.set_auto_newline_mode(sinks::always_insert);
        backend.add_stream(strm);

        backend.consume(rec, message);
        backend.consume(rec, message_with_newline);
        backend.consume(rec, empty_message);

        string_type expected = message + newline + message_with_newline + newline + newline;
        BOOST_CHECK(equal_strings(strm->str(), expected));
    }
    {
        backend_type backend;
        counting_stream_ptr strm = boost::make_shared< counting_stream_type >();
        backend.set_auto_newline_mode(sinks::insert_if_missing);
        backend.add_stream(strm);

        backend.consume(rec, message);
        backend.consume(rec, message_with_newline);
        backend.consume(rec, empty_message);

        string_type expected = message + newline + message_with_newline + newline;
        BOOST_CHECK(equal_strings(strm->str(), expected));
    }
}

// The test verifies that remove_stream() detaches only the specified stream.
BOOST_AUTO_TEST_CASE_TEMPLATE(remove_stream, CharT, char_types)
{
    using backend_type = sinks::basic_text_ostream_backend< CharT >;
    using string_type = typename backend_type::string_type;
    using counting_stream_type = counting_string_stream< CharT >;
    using counting_stream_ptr = boost::shared_ptr< counting_stream_type >;
    using data = test_data< CharT >;
    using record_view = logging::record_view;

    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    backend_type backend;
    counting_stream_ptr strm1 = boost::make_shared< counting_stream_type >();
    counting_stream_ptr strm2 = boost::make_shared< counting_stream_type >();
    counting_stream_ptr unattached_strm = boost::make_shared< counting_stream_type >();
    backend.add_stream(strm1);
    backend.add_stream(strm2);

    backend.remove_stream(strm1);

    // Removing a stream that is not attached to the backend has no effect.
    backend.remove_stream(unattached_strm);

    backend.consume(rec, data::abc());

    BOOST_CHECK(equal_strings(strm1->str(), string_type()));
    BOOST_CHECK(equal_strings(strm2->str(), string_type(data::abc()) + static_cast< CharT >('\n')));
    BOOST_CHECK(equal_strings(unattached_strm->str(), string_type()));
}

// The test verifies the auto_flush() and flush() methods.
BOOST_AUTO_TEST_CASE_TEMPLATE(auto_flush, CharT, char_types)
{
    using backend_type = sinks::basic_text_ostream_backend< CharT >;
    using counting_stream_type = counting_string_stream< CharT >;
    using counting_stream_ptr = boost::shared_ptr< counting_stream_type >;
    using data = test_data< CharT >;
    using record_view = logging::record_view;

    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    backend_type backend;
    counting_stream_ptr strm1 = boost::make_shared< counting_stream_type >();
    counting_stream_ptr strm2 = boost::make_shared< counting_stream_type >();
    backend.add_stream(strm1);
    backend.add_stream(strm2);

    backend.auto_flush(true);
    backend.consume(rec, data::abc());
    BOOST_CHECK_EQUAL(strm1->get_flush_count(), 1u);
    BOOST_CHECK_EQUAL(strm2->get_flush_count(), 1u);

    backend.auto_flush(false);
    backend.consume(rec, data::abc());
    BOOST_CHECK_EQUAL(strm1->get_flush_count(), 1u);
    BOOST_CHECK_EQUAL(strm2->get_flush_count(), 1u);

    backend.auto_flush();
    backend.consume(rec, data::abc());
    BOOST_CHECK_EQUAL(strm1->get_flush_count(), 2u);
    BOOST_CHECK_EQUAL(strm2->get_flush_count(), 2u);

    backend.auto_flush(false);
    backend.flush();
    BOOST_CHECK_EQUAL(strm1->get_flush_count(), 3u);
    BOOST_CHECK_EQUAL(strm2->get_flush_count(), 3u);
}

// The test verifies named constructor parameters.
BOOST_AUTO_TEST_CASE_TEMPLATE(parameterized_constructor, CharT, char_types)
{
    using backend_type = sinks::basic_text_ostream_backend< CharT >;
    using string_type = typename backend_type::string_type;
    using counting_stream_type = counting_string_stream< CharT >;
    using counting_stream_ptr = boost::shared_ptr< counting_stream_type >;
    using data = test_data< CharT >;
    using record_view = logging::record_view;

    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    backend_type backend(
        keywords::auto_flush = true,
        keywords::auto_newline_mode = sinks::always_insert);
    counting_stream_ptr strm = boost::make_shared< counting_stream_type >();
    backend.add_stream(strm);

    const CharT newline = static_cast< CharT >('\n');
    string_type message(data::abc());
    string_type message_with_newline(message);
    message_with_newline += newline;

    backend.consume(rec, message);
    BOOST_CHECK(equal_strings(strm->str(), message + newline));
    BOOST_CHECK_EQUAL(strm->get_flush_count(), 1u);

    backend.consume(rec, message_with_newline);
    BOOST_CHECK(equal_strings(strm->str(), message + newline + message_with_newline + newline));
    BOOST_CHECK_EQUAL(strm->get_flush_count(), 2u);
}
