/*
 *          Copyright Andrey Semashev 2007 - 2015.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   thread_id.cpp
 * \author Andrey Semashev
 * \date   08.1.2012
 *
 * \brief  This header is the Boost.Log library implementation, see the library documentation
 *         at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 */

#include <boost/log/detail/config.hpp>

#if !defined(BOOST_LOG_NO_THREADS)

#include <cstddef>
#include <cstdint>
#include <new>
#include <iostream>
#include <boost/throw_exception.hpp>
#if !defined(BOOST_WINDOWS)
#include <pthread.h>
#include <cstring>
#include <boost/predef/other/endian.h>
#else // !defined(BOOST_WINDOWS)
#include <boost/winapi/get_current_thread_id.hpp>
#endif // !defined(BOOST_WINDOWS)
#include <boost/log/detail/thread_id.hpp>
#include "id_formatting.hpp"
#include <boost/log/detail/header.hpp>

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace aux {

namespace {

#if !defined(BOOST_WINDOWS)

BOOST_INLINE_VARIABLE constexpr std::size_t headroom_size = sizeof(pthread_t) > sizeof(std::uintmax_t) ? 0u : (sizeof(std::uintmax_t) - sizeof(pthread_t));
BOOST_INLINE_VARIABLE constexpr std::size_t tid_size = sizeof(std::uintmax_t) - headroom_size;

//! The function returns current thread identifier
inline thread::id get_id_impl()
{
    // According to POSIX, pthread_t may not be an integer type:
    // http://pubs.opengroup.org/onlinepubs/009695399/basedefs/sys/types.h.html
    // For now we use the hackish cast to get some opaque number that hopefully correlates with system thread identification.
    thread::id::native_type int_id = 0;
    pthread_t pthread_id = pthread_self();
#if BOOST_ENDIAN_BIG_BYTE || BOOST_ENDIAN_BIG_WORD
    std::memcpy(reinterpret_cast< unsigned char* >(&int_id) + headroom_size, &pthread_id, tid_size);
#else
    std::memcpy(&int_id, &pthread_id, tid_size);
#endif
    return thread::id(int_id);
}

#else // !defined(BOOST_WINDOWS)

BOOST_INLINE_VARIABLE constexpr std::size_t tid_size = sizeof(boost::winapi::GetCurrentThreadId());

//! The function returns current process identifier
inline thread::id get_id_impl()
{
    return thread::id(boost::winapi::GetCurrentThreadId());
}

#endif // !defined(BOOST_WINDOWS)

} // namespace

namespace this_thread {

namespace {

struct id_storage
{
    alignas(thread::id) unsigned char m_storage[sizeof(thread::id)];
    bool m_initialized;
};

BOOST_LOG_CONSTINIT thread_local id_storage g_id_storage = {};

} // namespace

//! The function returns current thread identifier
BOOST_LOG_API thread::id const& get_id()
{
    id_storage& s = g_id_storage;
    if (BOOST_UNLIKELY(!s.m_initialized))
    {
        new (s.m_storage) thread::id(get_id_impl());
        s.m_initialized = true;
    }

    return *reinterpret_cast< thread::id const* >(s.m_storage);
}

} // namespace this_thread

// Used in default_sink.cpp
void format_thread_id(char* buf, std::size_t size, thread::id tid)
{
    format_id< tid_size >(buf, size, tid.native_id(), false);
}

template< typename CharT, typename TraitsT >
BOOST_LOG_API std::basic_ostream< CharT, TraitsT >& operator<< (std::basic_ostream< CharT, TraitsT >& strm, thread::id const& tid)
{
    if (strm.good())
    {
        CharT buf[tid_size * 2 + 3]; // 2 chars per byte + 3 chars for the leading 0x and terminating zero
        format_id< tid_size >(buf, sizeof(buf) / sizeof(*buf), tid.native_id(), (strm.flags() & std::ios_base::uppercase) != 0);

        strm << buf;
    }

    return strm;
}

#if defined(BOOST_LOG_USE_CHAR)
template BOOST_LOG_API
std::basic_ostream< char, std::char_traits< char > >&
operator<< (std::basic_ostream< char, std::char_traits< char > >& strm, thread::id const& tid);
#endif // defined(BOOST_LOG_USE_CHAR)

#if defined(BOOST_LOG_USE_WCHAR_T)
template BOOST_LOG_API
std::basic_ostream< wchar_t, std::char_traits< wchar_t > >&
operator<< (std::basic_ostream< wchar_t, std::char_traits< wchar_t > >& strm, thread::id const& tid);
#endif // defined(BOOST_LOG_USE_WCHAR_T)

} // namespace aux

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>

#endif // !defined(BOOST_LOG_NO_THREADS)
