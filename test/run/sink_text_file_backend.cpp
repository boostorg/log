/*
 *             Copyright Andrey Semashev 2026.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   sink_text_file_backend.cpp
 * \author Andrey Semashev
 * \date   29.12.2026
 *
 * \brief  This file contains tests for the \c text_file_backend class.
 */

#define BOOST_TEST_MODULE sink_text_file_backend

// The tests use the Boost.Filesystem v4 API.
#define BOOST_FILESYSTEM_VERSION 4

#include <boost/log/sinks/text_file_backend.hpp>
#include <boost/log/sinks/auto_newline_mode.hpp>
#include <boost/log/attributes/time_traits.hpp>
#include <boost/date_time/posix_time/posix_time.hpp>
#include <boost/date_time/time_facet.hpp>
#include <boost/filesystem/path.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/filesystem/directory.hpp>
#include <boost/test/unit_test.hpp>
#include <boost/config.hpp>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <chrono>
#include <string>
#include <sstream>
#include <ios>
#include <utility>
#include <algorithm>

#include "char_definitions.hpp"
#include "make_record.hpp"
#include "test_file_utils.hpp"

namespace fs = boost::filesystem;

namespace logging = boost::log;
namespace sinks = logging::sinks;
namespace keywords = logging::keywords;
namespace date_time = boost::date_time;
namespace posix_time = boost::posix_time;

using record_view = logging::record_view;
//! The \c text_file_backend operates on \c char only, so the \c char test data is used directly.
using data = test_data< char >;

namespace {

//! Formats the given file name pattern by substituting its date and time placeholders with the
//! values from the given time point, in the same way the text_file_backend does when it generates
//! a file name from a pattern.
std::string format_file_name_pattern(std::string const& pattern, posix_time::ptime const& time_point)
{
    date_time::time_facet< posix_time::ptime, char > facet(1u);
    facet.format(pattern.c_str());
    std::ostringstream strm;
    std::ostreambuf_iterator< char > sbuf_it(strm);
    facet.put(sbuf_it, strm, strm.fill(), time_point);
    return strm.str();
}

} // namespace

// The test verifies that consume() writes the message to the file named by the file name pattern.
BOOST_FIXTURE_TEST_CASE(basic_writing, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    sinks::text_file_backend backend(keywords::file_name = dir / "test_%3N.log");

    // No file is opened until the first record is consumed.
    BOOST_CHECK(backend.get_current_file_name().empty());

    backend.consume(rec, data::abc());
    backend.flush();

    // The first file uses the initial (zero) file counter.
    BOOST_CHECK_EQUAL(backend.get_current_file_name().filename().string(), std::string("test_000.log"));
    BOOST_CHECK(file_exists("test_000.log"));
    BOOST_CHECK_EQUAL(read_file("test_000.log"), std::string(data::abc()) + "\n");
}

// The test verifies all automatic newline insertion modes.
BOOST_FIXTURE_TEST_CASE(auto_newline_mode, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    const char newline = '\n';
    const std::string message(data::abc());
    const std::string message_with_newline = message + newline;

    {
        sinks::text_file_backend backend(keywords::file_name = dir / "disabled_%3N.log");
        backend.set_auto_newline_mode(sinks::disabled_auto_newline);
        backend.consume(rec, message);
        backend.consume(rec, message_with_newline);
        backend.flush();
        BOOST_CHECK_EQUAL(read_file("disabled_000.log"), message + message_with_newline);
    }
    {
        sinks::text_file_backend backend(keywords::file_name = dir / "always_%3N.log");
        backend.set_auto_newline_mode(sinks::always_insert);
        backend.consume(rec, message);
        backend.consume(rec, message_with_newline);
        backend.flush();
        BOOST_CHECK_EQUAL(read_file("always_000.log"), message + newline + message_with_newline + newline);
    }
    {
        sinks::text_file_backend backend(keywords::file_name = dir / "insert_%3N.log");
        // insert_if_missing is the default mode.
        backend.consume(rec, message);
        backend.consume(rec, message_with_newline);
        backend.flush();
        BOOST_CHECK_EQUAL(read_file("insert_000.log"), message + newline + message_with_newline);
    }
}

// The test verifies that the append open mode appends to an already existing file.
BOOST_FIXTURE_TEST_CASE(append_mode, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    create_file("app_000.log", "existing\n");

    sinks::text_file_backend backend(
        keywords::file_name = dir / "app_%3N.log",
        keywords::open_mode = std::ios_base::app);
    backend.consume(rec, data::def());
    backend.flush();

    BOOST_CHECK_EQUAL(read_file("app_000.log"), std::string("existing\n") + data::def() + "\n");
}

// The test verifies that the file is rotated upon reaching the rotation size and that the
// file collector enforces the maximum number of stored files.
BOOST_FIXTURE_TEST_CASE(rotation_by_size, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    const std::uintmax_t rotation_size = 30u;

    sinks::text_file_backend backend(keywords::file_name = dir / "rot_%3N.log");
    backend.set_rotation_size(rotation_size);
    backend.set_file_collector(sinks::file::make_collector(
        keywords::target = dir, keywords::max_files = 3u));

    // data::zero_to_five() is "012345" (6 characters), i.e. 7 characters per record with the
    // trailing newline. With a 30-character rotation size a new file is started roughly every
    // fifth record.
    const unsigned int record_count = 15u;
    for (unsigned int i = 0u; i < record_count; ++i)
        backend.consume(rec, data::zero_to_five());
    backend.flush();

    // Rotation must have taken place (the backend no longer writes to the first file) and the
    // collector must have removed the oldest files so that no more than max_files + 1 (the
    // currently open file) remain on disk.
    BOOST_CHECK(count_files() >= 2u);
    BOOST_CHECK(count_files() <= 4u);

    // (zero_to_five() + newline) per record + an extra byte per newline on Windows
    std::uintmax_t max_total_size = (std::char_traits< char >::length(data::zero_to_five()) + 1u) * record_count;
#if defined(BOOST_WINDOWS)
    max_total_size += record_count;
#endif
    BOOST_CHECK(total_size() <= max_total_size);

    // The rotation size is a soft limit that is checked at log record granularity before each
    // record is written, so an individual log file may overshoot it by the trailing newline of
    // its last record. Moreover, on Windows every newline is written as two bytes ('\r\n') while
    // the backend accounts for it as a single byte, so the on-disk size may exceed the accounted
    // size by the number of newlines in the file. Verify that each log file stays within the
    // rotation size plus this slack.
    for (fs::recursive_directory_iterator it(dir), end; it != end; ++it)
    {
        if (!fs::is_regular_file(*it))
            continue;

        std::uintmax_t slack_size = 1u;
#if defined(BOOST_WINDOWS)
        const std::string content = read_file(it->path().filename());
        const std::size_t newline_count = static_cast< std::size_t >(
            std::count(content.begin(), content.end(), '\n'));
        slack_size += newline_count;
#endif
        const std::uintmax_t file_size = fs::file_size(it->path());
        BOOST_CHECK_MESSAGE(file_size <= (rotation_size + slack_size),
            "Log file " << it->path().filename().string() << " has size " << file_size
            << ", which exceeds the rotation size " << rotation_size
            << " plus the allowed slack of " << slack_size);
    }
}

// The test verifies time-based file rotation using a short rotation interval.
BOOST_FIXTURE_TEST_CASE(rotation_by_time, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    sinks::text_file_backend backend(keywords::file_name = dir / "timed_%3N.log");
    backend.set_time_based_rotation(
        sinks::file::rotation_at_time_interval(boost::posix_time::seconds(1)));

    // The first record opens the initial file. The predicate is first consulted when the next
    // record is written to an already open file, which initializes the rotation time point.
    backend.consume(rec, data::abc());
    backend.consume(rec, data::def());

    // Wait until the rotation interval has elapsed.
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));

    // This record triggers the time-based rotation, so a new file is opened.
    backend.consume(rec, data::aaa());
    backend.flush();

    BOOST_CHECK_EQUAL(backend.get_current_file_name().filename().string(), std::string("timed_001.log"));
    BOOST_CHECK(file_exists("timed_000.log"));
    BOOST_CHECK(file_exists("timed_001.log"));
}

// The test verifies the explicit rotate_file() method.
BOOST_FIXTURE_TEST_CASE(explicit_rotate, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    sinks::text_file_backend backend(keywords::file_name = dir / "rot_%3N.log");
    backend.consume(rec, data::abc());
    backend.flush();
    BOOST_CHECK_EQUAL(backend.get_current_file_name().filename().string(), std::string("rot_000.log"));

    backend.rotate_file();

    // After the rotation no file is open.
    BOOST_CHECK(backend.get_current_file_name().empty());

    // The next record is written to a new file with an incremented counter.
    backend.consume(rec, data::def());
    backend.flush();
    BOOST_CHECK_EQUAL(backend.get_current_file_name().filename().string(), std::string("rot_001.log"));
    BOOST_CHECK(file_exists("rot_000.log"));
    BOOST_CHECK(file_exists("rot_001.log"));
}

// The test verifies that the rotated file is renamed according to the target file name pattern.
BOOST_FIXTURE_TEST_CASE(target_file_name, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    sinks::text_file_backend backend(
        keywords::file_name = dir / "src_%3N.log",
        keywords::target_file_name = dir / "dst_%3N.log");
    backend.consume(rec, data::abc());
    backend.flush();
    BOOST_CHECK(file_exists("src_000.log"));

    backend.rotate_file();

    // The file is renamed upon rotation.
    BOOST_CHECK(!file_exists("src_000.log"));
    BOOST_CHECK(file_exists("dst_000.log"));
}

// The test verifies the file open and close handlers.
BOOST_FIXTURE_TEST_CASE(open_close_handlers, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    sinks::text_file_backend backend(keywords::file_name = dir / "hand_%3N.log");
    backend.set_open_handler(
        [](sinks::text_file_backend::stream_type& strm) { strm << "OPEN"; });
    backend.set_close_handler(
        [](sinks::text_file_backend::stream_type& strm) { strm << "CLOSE"; });

    backend.consume(rec, data::abc());
    backend.flush();

    // The close handler is invoked when the file is closed, which happens upon rotation.
    backend.rotate_file();

    BOOST_CHECK_EQUAL(read_file("hand_000.log"), std::string("OPEN") + data::abc() + "\nCLOSE");
}

// The test verifies that the final rotation is performed upon backend destruction by default and
// can be disabled.
BOOST_FIXTURE_TEST_CASE(final_rotation, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    {
        sinks::text_file_backend backend(
            keywords::file_name = dir / "src_%3N.log",
            keywords::target_file_name = dir / "dst_%3N.log");
        backend.consume(rec, data::abc());
        backend.flush();
        BOOST_CHECK(file_exists("src_000.log"));
        // The final rotation (enabled by default) renames the file upon destruction.
    }
    BOOST_CHECK(!file_exists("src_000.log"));
    BOOST_CHECK(file_exists("dst_000.log"));

    {
        sinks::text_file_backend backend(
            keywords::file_name = dir / "keep_%3N.log",
            keywords::target_file_name = dir / "keep_dst_%3N.log",
            keywords::enable_final_rotation = false);
        backend.consume(rec, data::abc());
        backend.flush();
    }
    // Without the final rotation the file keeps its original name.
    BOOST_CHECK(file_exists("keep_000.log"));
    BOOST_CHECK(!file_exists("keep_dst_000.log"));
}

// The test verifies that the file counter placeholder (%N) is substituted into the file name with
// the specified width and that the counter is incremented upon rotation.
BOOST_FIXTURE_TEST_CASE(file_name_counter, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    {
        // A counter with the width of 3 is zero-filled.
        sinks::text_file_backend backend(keywords::file_name = dir / "w3_%3N.log");
        backend.consume(rec, data::abc());
        backend.flush();
        BOOST_CHECK_EQUAL(backend.get_current_file_name().filename().string(), std::string("w3_000.log"));
        BOOST_CHECK(file_exists("w3_000.log"));

        backend.rotate_file();
        backend.consume(rec, data::def());
        backend.flush();
        BOOST_CHECK_EQUAL(backend.get_current_file_name().filename().string(), std::string("w3_001.log"));
        BOOST_CHECK(file_exists("w3_001.log"));
    }
    {
        // A counter with the width of 5 is zero-filled.
        sinks::text_file_backend backend(keywords::file_name = dir / "w5_%5N.log");
        backend.consume(rec, data::abc());
        backend.flush();
        BOOST_CHECK_EQUAL(backend.get_current_file_name().filename().string(), std::string("w5_00000.log"));
        BOOST_CHECK(file_exists("w5_00000.log"));
    }
    {
        // A counter without the width specification is not zero-filled.
        sinks::text_file_backend backend(keywords::file_name = dir / "nw_%N.log");
        backend.consume(rec, data::abc());
        backend.flush();
        BOOST_CHECK_EQUAL(backend.get_current_file_name().filename().string(), std::string("nw_0.log"));
        BOOST_CHECK(file_exists("nw_0.log"));
    }
}

// The test verifies that the date and time placeholders are substituted into the file name with
// the current date and time values.
BOOST_FIXTURE_TEST_CASE(file_name_date_time, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    const std::string pattern = "log_%Y%m%d_%H%M%S.log";
    sinks::text_file_backend backend(keywords::file_name = dir / pattern);

    // The file name is generated from the current date and time when the file is opened upon the
    // first record. The time is captured before and after the record, and the format pattern
    // is arranged so that later timestamps are lexicographically greater than earlier ones.
    // This lets us check if the filename has timestamp between the "before" and "after" thresholds.
    posix_time::ptime time_before = logging::attributes::local_time_traits::get_clock();
    backend.consume(rec, data::abc());
    backend.flush();
    posix_time::ptime time_after = logging::attributes::local_time_traits::get_clock();

    const std::string actual_name = backend.get_current_file_name().filename().string();
    const std::string expected_name_before = format_file_name_pattern(pattern, time_before);
    const std::string expected_name_after = format_file_name_pattern(pattern, time_after);
    BOOST_CHECK_MESSAGE(actual_name >= expected_name_before && actual_name <= expected_name_after,
        "Unexpected file name '" << actual_name << "', expected between '"
        << expected_name_before << "' and '" << expected_name_after << "'");

    BOOST_CHECK(file_exists(actual_name.c_str()));
}

// The test verifies that the target file name pattern, including the file counter placeholder, is
// used to rename the log file upon rotation.
BOOST_FIXTURE_TEST_CASE(target_file_name_counter, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    sinks::text_file_backend backend(
        keywords::file_name = dir / "src_%3N.log",
        keywords::target_file_name = dir / "dst_%5N.log");
    backend.consume(rec, data::abc());
    backend.flush();
    BOOST_CHECK(file_exists("src_000.log"));

    backend.rotate_file();

    // The file is renamed to the target file name pattern using the same file counter.
    BOOST_CHECK(!file_exists("src_000.log"));
    BOOST_CHECK(file_exists("dst_00000.log"));

    // The next log file uses the incremented file counter.
    backend.consume(rec, data::def());
    backend.flush();
    BOOST_CHECK(file_exists("src_001.log"));
}

// The test verifies that the date and time placeholders in the target file name pattern are
// substituted upon rotation.
BOOST_FIXTURE_TEST_CASE(target_file_name_date_time, temp_dir_fixture)
{
    record_view rec = make_record_view();
    BOOST_REQUIRE(!!rec);

    const std::string target_pattern = "dst_%Y%m%d%H%M%S.log";
    sinks::text_file_backend backend(
        keywords::file_name = dir / "src_%3N.log",
        keywords::target_file_name = dir / target_pattern);
    backend.consume(rec, data::abc());
    backend.flush();
    BOOST_CHECK(file_exists("src_000.log"));

    // The file is renamed upon rotation using the current date and time, which is captured before
    // and after the rotation. The target format pattern is arranged so that later timestamps are
    // lexicographically greater than earlier ones. This lets us check if the filename has
    // timestamp between the "before" and "after" thresholds.
    posix_time::ptime time_before = logging::attributes::local_time_traits::get_clock();
    backend.rotate_file();
    posix_time::ptime time_after = logging::attributes::local_time_traits::get_clock();

    BOOST_CHECK(!file_exists("src_000.log"));

    std::string actual_name;
    for (fs::directory_iterator it(dir), end; it != end; ++it)
    {
        if (!fs::is_regular_file(*it))
            continue;

        fs::path filename = it->path().filename();
        std::string fname = filename.string();
        if (fname.substr(0u, 4u) == "dst_" && filename.extension().string() == ".log")
        {
            actual_name = std::move(fname);
            break;
        }
    }

    BOOST_REQUIRE_MESSAGE(!actual_name.empty(), "No rotated file was found");

    const std::string expected_name_before = format_file_name_pattern(target_pattern, time_before);
    const std::string expected_name_after = format_file_name_pattern(target_pattern, time_after);
    BOOST_CHECK_MESSAGE(actual_name >= expected_name_before && actual_name <= expected_name_after,
        "Unexpected rotated file name '" << actual_name << "', expected between '"
        << expected_name_before << "' and '" << expected_name_after << "'");
}
