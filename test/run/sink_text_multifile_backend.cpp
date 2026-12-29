/*
 *             Copyright Andrey Semashev 2026.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   sink_text_multifile_backend.cpp
 * \author Andrey Semashev
 * \date   29.12.2026
 *
 * \brief  This file contains tests for the \c text_multifile_backend class.
 */

#define BOOST_TEST_MODULE sink_text_multifile_backend

// The tests use the Boost.Filesystem v4 API.
#define BOOST_FILESYSTEM_VERSION 4

#include <boost/log/sinks/text_multifile_backend.hpp>
#include <boost/log/sinks/auto_newline_mode.hpp>
#include <boost/log/attributes/attribute_set.hpp>
#include <boost/log/attributes/constant.hpp>
#include <boost/log/attributes/value_extraction.hpp>
#include <boost/filesystem/path.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/test/unit_test.hpp>
#include <string>

#include "char_definitions.hpp"
#include "make_record.hpp"
#include "test_file_utils.hpp"

namespace fs = boost::filesystem;

namespace logging = boost::log;
namespace sinks = logging::sinks;
namespace keywords = logging::keywords;
namespace attrs = logging::attributes;

using record_view = logging::record_view;
//! The \c text_multifile_backend operates on \c char only, so the \c char test data is used directly.
using data = test_data< char >;

// The test verifies that consume() writes the message to the file returned by the file name composer.
BOOST_FIXTURE_TEST_CASE(basic_writing, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    sinks::text_multifile_backend backend;
    backend.set_file_name_composer(
        [this](record_view const&) -> fs::path { return dir / "test.log"; });

    backend.consume(rec, data::abc());

    BOOST_CHECK(file_exists("test.log"));
    BOOST_CHECK_EQUAL(read_file("test.log"), std::string(data::abc()) + "\n");
}

// The test verifies that the file name composer can select the target file based on the log record
// attribute values, so that different records are distributed among different files.
BOOST_FIXTURE_TEST_CASE(file_selection_by_attribute, temp_dir_fixture)
{
    using attr_set = logging::attribute_set;

    attr_set attrs1;
    attrs1[data::attr1()] = attrs::constant< unsigned int >(1u);
    attr_set attrs2;
    attrs2[data::attr1()] = attrs::constant< unsigned int >(2u);

    record_view rec1 = make_record_view(attrs1);
    record_view rec2 = make_record_view(attrs2);
    BOOST_REQUIRE(!!rec1);
    BOOST_REQUIRE(!!rec2);

    sinks::text_multifile_backend backend;
    backend.set_file_name_composer(
        [this](record_view const& rec) -> fs::path
        {
            unsigned int value = rec[data::attr1()].extract_or_default(0u);
            return dir / ("file_" + std::to_string(value) + ".log");
        });

    backend.consume(rec1, data::abc());
    backend.consume(rec2, data::def());

    BOOST_CHECK(file_exists("file_1.log"));
    BOOST_CHECK(file_exists("file_2.log"));
    BOOST_CHECK_EQUAL(read_file("file_1.log"), std::string(data::abc()) + "\n");
    BOOST_CHECK_EQUAL(read_file("file_2.log"), std::string(data::def()) + "\n");
}

// The test verifies all automatic newline insertion modes.
BOOST_FIXTURE_TEST_CASE(auto_newline_mode, temp_dir_fixture)
{
    record_view rec = make_record_view();
    const char newline = '\n';
    const std::string message(data::abc());
    const std::string message_with_newline = message + newline;

    {
        sinks::text_multifile_backend backend(
            keywords::auto_newline_mode = sinks::disabled_auto_newline);
        backend.set_file_name_composer(
            [this](record_view const&) -> fs::path { return dir / "disabled.log"; });
        backend.consume(rec, message);
        backend.consume(rec, message_with_newline);
        BOOST_CHECK_EQUAL(read_file("disabled.log"), message + message_with_newline);
    }
    {
        sinks::text_multifile_backend backend(
            keywords::auto_newline_mode = sinks::always_insert);
        backend.set_file_name_composer(
            [this](record_view const&) -> fs::path { return dir / "always.log"; });
        backend.consume(rec, message);
        backend.consume(rec, message_with_newline);
        BOOST_CHECK_EQUAL(read_file("always.log"), message + newline + message_with_newline + newline);
    }
    {
        sinks::text_multifile_backend backend(
            keywords::auto_newline_mode = sinks::insert_if_missing);
        backend.set_file_name_composer(
            [this](record_view const&) -> fs::path { return dir / "insert.log"; });
        backend.consume(rec, message);
        backend.consume(rec, message_with_newline);
        BOOST_CHECK_EQUAL(read_file("insert.log"), message + newline + message_with_newline);
    }
}

// The test verifies that consecutive records written to the same file are appended.
BOOST_FIXTURE_TEST_CASE(appending, temp_dir_fixture)
{
    record_view rec = make_record_view();

    sinks::text_multifile_backend backend;
    backend.set_file_name_composer(
        [this](record_view const&) -> fs::path { return dir / "append.log"; });

    backend.consume(rec, data::abc());
    backend.consume(rec, data::def());
    backend.consume(rec, data::zz());

    BOOST_CHECK_EQUAL(read_file("append.log"),
        std::string(data::abc()) + "\n" + data::def() + "\n" + data::zz() + "\n");
}

// The test verifies that the directories leading to the target file are created automatically.
BOOST_FIXTURE_TEST_CASE(subdirectory_creation, temp_dir_fixture)
{
    record_view rec = make_record_view();

    sinks::text_multifile_backend backend;
    backend.set_file_name_composer(
        [this](record_view const&) -> fs::path { return dir / "sub" / "dir" / "test.log"; });

    backend.consume(rec, data::abc());

    BOOST_CHECK(fs::exists(dir / "sub" / "dir"));
    BOOST_CHECK(file_exists("sub/dir/test.log"));
    BOOST_CHECK_EQUAL(read_file("sub/dir/test.log"), std::string(data::abc()) + "\n");
}

// The test verifies that consuming records without a file name composer has no effect.
BOOST_FIXTURE_TEST_CASE(no_composer, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    sinks::text_multifile_backend backend;
    // No file name composer is set, so the backend has nowhere to write.
    backend.consume(rec, data::abc());
    backend.consume(rec, data::def());

    BOOST_CHECK_EQUAL(count_files(), 0u);
}

// The test verifies the named constructor parameters.
BOOST_FIXTURE_TEST_CASE(parameterized_constructor, temp_dir_fixture)
{
    record_view rec = make_record_view();
    const char newline = '\n';
    const std::string message(data::abc());

    sinks::text_multifile_backend backend(
        keywords::auto_newline_mode = sinks::always_insert);
    backend.set_file_name_composer(
        [this](record_view const&) -> fs::path { return dir / "param.log"; });

    backend.consume(rec, message);

    BOOST_CHECK_EQUAL(read_file("param.log"), message + newline);
}
