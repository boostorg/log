/*
 *          Copyright Andrey Semashev 2007 - 2015.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   severity_level.cpp
 * \author Andrey Semashev
 * \date   10.05.2008
 *
 * \brief  This header is the Boost.Log library implementation, see the library documentation
 *         at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 */

#include <boost/log/detail/config.hpp>
#include <cstdint>
#include <boost/log/sources/severity_feature.hpp>

#include <boost/log/detail/header.hpp>

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace sources {

namespace aux {

namespace {

#if !defined(BOOST_LOG_NO_THREADS)
BOOST_LOG_CONSTINIT thread_local std::uintmax_t g_severity = 0u;
#else
BOOST_LOG_CONSTINIT std::uintmax_t g_severity = 0u;
#endif

} // namespace

//! The method returns the severity level for the current thread
BOOST_LOG_API std::uintmax_t& get_severity_level()
{
    return g_severity;
}

} // namespace aux

} // namespace sources

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>
