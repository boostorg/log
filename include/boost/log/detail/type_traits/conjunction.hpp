/*
 *             Copyright Andrey Semashev 2027.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   conjunction.hpp
 * \author Andrey Semashev
 * \date   02.01.2027
 *
 * \brief  This header is the Boost.Log library implementation, see the library documentation
 *         at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 */

#ifndef BOOST_LOG_DETAIL_TYPE_TRAITS_CONJUNCTION_HPP_INCLUDED_
#define BOOST_LOG_DETAIL_TYPE_TRAITS_CONJUNCTION_HPP_INCLUDED_

#include <type_traits>
#include <boost/log/detail/config.hpp>

#ifdef BOOST_HAS_PRAGMA_ONCE
#pragma once
#endif

#if (defined(__cpp_lib_logical_traits) && (__cpp_lib_logical_traits >= 201510l)) || \
    (defined(BOOST_MSSTL_VERSION) && (BOOST_MSSTL_VERSION >= 140) && (_MSC_FULL_VER >= 190023918) && (BOOST_CXX_VERSION >= 201703l))

namespace boost {
BOOST_LOG_OPEN_NAMESPACE
namespace aux {

using std::conjunction;

} // namespace aux
BOOST_LOG_CLOSE_NAMESPACE // namespace log
} // namespace boost

#else

#include <boost/type_traits/conjunction.hpp>

namespace boost {
BOOST_LOG_OPEN_NAMESPACE
namespace aux {

using boost::conjunction;

} // namespace aux
BOOST_LOG_CLOSE_NAMESPACE // namespace log
} // namespace boost

#endif

#endif // BOOST_LOG_DETAIL_TYPE_TRAITS_CONJUNCTION_HPP_INCLUDED_
