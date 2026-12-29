/*
 *             Copyright Andrey Semashev 2026.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   test_file_utils.hpp
 * \author Andrey Semashev
 * \date   29.12.2026
 *
 * \brief  This header contains utilities shared by the tests for the file based sink backends.
 */

#ifndef BOOST_LOG_TESTS_TEST_FILE_UTILS_HPP_INCLUDED_
#define BOOST_LOG_TESTS_TEST_FILE_UTILS_HPP_INCLUDED_

#include <cstddef>
#include <cstdint>
#include <ios>
#include <string>
#include <sstream>
#include <boost/config.hpp>
#include <boost/filesystem/path.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/filesystem/directory.hpp>
#include <boost/filesystem/fstream.hpp>
#include <boost/system/error_code.hpp>
#include <boost/test/unit_test.hpp>
#include <boost/test/results_collector.hpp>
#include <boost/test/framework.hpp>

/*!
 * A fixture that creates a unique temporary directory for the duration of a test case.
 *
 * The directory name is derived from the test module name (BOOST_TEST_MODULE) so that
 * directories created by different tests can be told apart. The directory is removed
 * automatically when the test case passes. If the test case fails (or is aborted), the
 * directory is intentionally left behind to ease post mortem inspection.
 */
struct temp_dir_fixture
{
    //! The path of the temporary directory.
    boost::filesystem::path dir;

    temp_dir_fixture() :
        dir(boost::filesystem::temp_directory_path() / boost::filesystem::unique_path("boost_log_test_" BOOST_STRINGIZE(BOOST_TEST_MODULE) "-%%%%-%%%%-%%%%-%%%%"))
    {
        boost::filesystem::create_directories(dir);
    }

    ~temp_dir_fixture()
    {
        // The results of the currently executing test case are queried to decide whether the
        // temporary directory should be removed. A passing test case cleans up after itself,
        // while a failing one keeps its files around for inspection.
        boost::unit_test::test_results const& test_result =
            boost::unit_test::results_collector.results(
                boost::unit_test::framework::current_test_case_id());

        boost::system::error_code ec;
        if (test_result.passed())
            boost::filesystem::remove_all(dir, ec);
    }

    temp_dir_fixture(temp_dir_fixture const&) = delete;
    temp_dir_fixture& operator= (temp_dir_fixture const&) = delete;

    //! Returns the full path of the given path relative to the temporary directory.
    boost::filesystem::path path(boost::filesystem::path const& relative_path) const
    {
        return dir / relative_path;
    }

    //! Creates a file with the given content in the temporary directory.
    void create_file(boost::filesystem::path const& relative_path, std::string const& content) const
    {
        boost::filesystem::path file_path = path(relative_path);
        {
            boost::filesystem::ofstream strm(file_path);
            strm << content;
        }
    }

    //! Checks whether the given path exists in the temporary directory.
    bool file_exists(boost::filesystem::path const& relative_path) const
    {
        return boost::filesystem::exists(path(relative_path));
    }

    //! Reads the whole content of the given file using an input string stream.
    std::string read_file(boost::filesystem::path const& relative_path) const
    {
        boost::filesystem::ifstream strm(path(relative_path));
        std::ostringstream content;
        content << strm.rdbuf();
        return content.str();
    }

    //! Returns the number of regular files in the temporary directory (recursively).
    std::size_t count_files() const
    {
        std::size_t count = 0;
        boost::system::error_code ec;
        if (boost::filesystem::exists(dir))
        {
            boost::filesystem::recursive_directory_iterator it(dir, ec), end;
            for (; !ec && it != end; it.increment(ec))
                if (boost::filesystem::is_regular_file(*it))
                    ++count;
        }
        return count;
    }

    //! Returns the total size, in bytes, of all regular files in the temporary directory (recursively).
    std::uintmax_t total_size() const
    {
        std::uintmax_t size = 0;
        boost::system::error_code ec;
        if (boost::filesystem::exists(dir))
        {
            boost::filesystem::recursive_directory_iterator it(dir, ec), end;
            for (; !ec && it != end; it.increment(ec))
                if (boost::filesystem::is_regular_file(*it))
                    size += boost::filesystem::file_size(*it, ec);
        }
        return size;
    }
};

#endif // BOOST_LOG_TESTS_TEST_FILE_UTILS_HPP_INCLUDED_
