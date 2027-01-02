/*
 *             Copyright Andrey Semashev 2027.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   type_identity.hpp
 * \author Andrey Semashev
 * \date   02.01.2027
 *
 * \brief  This header is the Boost.Log library implementation, see the library documentation
 *         at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 */

#ifndef BOOST_LOG_DETAIL_TYPE_TRAITS_TYPE_IDENTITY_HPP_INCLUDED_
#define BOOST_LOG_DETAIL_TYPE_TRAITS_TYPE_IDENTITY_HPP_INCLUDED_

#include <type_traits>
#include <boost/log/detail/config.hpp>

#ifdef BOOST_HAS_PRAGMA_ONCE
#pragma once
#endif

#if (defined(__cpp_lib_type_identity) && (__cpp_lib_type_identity >= 201806l)) || \
    /* Note: MSVC 19.21 does not define _MSVC_LANG to 202002 in c++latest (C++20) mode but to a value larger than 201703 */ \
    (defined(BOOST_MSSTL_VERSION) && (BOOST_MSSTL_VERSION >= 142) && (_MSC_VER >= 1921) && (BOOST_CXX_VERSION > 201703l))

namespace boost {
BOOST_LOG_OPEN_NAMESPACE
namespace aux {

using std::type_identity;

} // namespace aux
BOOST_LOG_CLOSE_NAMESPACE // namespace log
} // namespace boost

#else

#include <boost/type_traits/type_identity.hpp>

namespace boost {
BOOST_LOG_OPEN_NAMESPACE
namespace aux {

using boost::type_identity;

} // namespace aux
BOOST_LOG_CLOSE_NAMESPACE // namespace log
} // namespace boost

#endif

#endif // BOOST_LOG_DETAIL_TYPE_TRAITS_TYPE_IDENTITY_HPP_INCLUDED_
