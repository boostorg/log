/*
 *          Copyright Andrey Semashev 2007 - 2015.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   once_block.cpp
 * \author Andrey Semashev
 * \date   23.06.2010
 *
 * \brief  This file is the Boost.Log library implementation, see the library documentation
 *         at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 *
 * The code in this file is based on the \c call_once function implementation in Boost.Thread.
 */

#include <boost/log/detail/config.hpp>
#include <boost/log/utility/once_block.hpp>
#ifndef BOOST_LOG_NO_THREADS

#include <cstdlib>
#include <boost/assert.hpp>

#if defined(BOOST_THREAD_PLATFORM_WIN32)

#include <boost/winapi/wait.hpp> // INFINITE
#include <boost/winapi/srw_lock.hpp>
#include <boost/winapi/condition_variable.hpp>
#include <boost/log/detail/header.hpp>

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace aux {

namespace {

boost::winapi::SRWLOCK_ g_once_block_mutex = BOOST_WINAPI_SRWLOCK_INIT;
boost::winapi::CONDITION_VARIABLE_ g_once_block_cond = BOOST_WINAPI_CONDITION_VARIABLE_INIT;

} // namespace

BOOST_LOG_API bool once_block_sentry::enter_once_block() const noexcept
{
    boost::winapi::AcquireSRWLockExclusive(&g_once_block_mutex);

    once_block_flag& flag = m_flag;
    while (flag.status.load(boost::memory_order_relaxed) != once_block_flag::initialized)
    {
        if (flag.status.load(boost::memory_order_relaxed) == once_block_flag::uninitialized)
        {
            flag.status.store(once_block_flag::being_initialized, boost::memory_order_relaxed);
            boost::winapi::ReleaseSRWLockExclusive(&g_once_block_mutex);

            // Invoke the initializer block
            return false;
        }
        else
        {
            while (flag.status.load(boost::memory_order_relaxed) == once_block_flag::being_initialized)
            {
                BOOST_VERIFY(boost::winapi::SleepConditionVariableSRW(
                    &g_once_block_cond, &g_once_block_mutex, boost::winapi::INFINITE_, 0));
            }
        }
    }

    boost::winapi::ReleaseSRWLockExclusive(&g_once_block_mutex);

    return true;
}

BOOST_LOG_API void once_block_sentry::commit() noexcept
{
    boost::winapi::AcquireSRWLockExclusive(&g_once_block_mutex);

    // The initializer executed successfully
    m_flag.status.store(once_block_flag::initialized, boost::memory_order_release);

    boost::winapi::ReleaseSRWLockExclusive(&g_once_block_mutex);
    boost::winapi::WakeAllConditionVariable(&g_once_block_cond);
}

BOOST_LOG_API void once_block_sentry::rollback() noexcept
{
    boost::winapi::AcquireSRWLockExclusive(&g_once_block_mutex);

    // The initializer failed, marking the flag as if it hasn't run at all
    m_flag.status.store(once_block_flag::uninitialized, boost::memory_order_relaxed);

    boost::winapi::ReleaseSRWLockExclusive(&g_once_block_mutex);
    boost::winapi::WakeAllConditionVariable(&g_once_block_cond);
}

} // namespace aux

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>

#elif defined(BOOST_THREAD_PLATFORM_PTHREAD)

#include <pthread.h>
#include <boost/log/detail/header.hpp>

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace aux {

namespace {

pthread_mutex_t g_once_block_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t g_once_block_cond = PTHREAD_COND_INITIALIZER;

} // namespace

BOOST_LOG_API bool once_block_sentry::enter_once_block() const noexcept
{
    BOOST_VERIFY(!pthread_mutex_lock(&g_once_block_mutex));

    once_block_flag& flag = m_flag;
    while (flag.status.load(boost::memory_order_relaxed) != once_block_flag::initialized)
    {
        if (flag.status.load(boost::memory_order_relaxed) == once_block_flag::uninitialized)
        {
            flag.status.store(once_block_flag::being_initialized, boost::memory_order_relaxed);
            BOOST_VERIFY(!pthread_mutex_unlock(&g_once_block_mutex));

            // Invoke the initializer block
            return false;
        }
        else
        {
            while (flag.status.load(boost::memory_order_relaxed) == once_block_flag::being_initialized)
            {
                BOOST_VERIFY(!pthread_cond_wait(&g_once_block_cond, &g_once_block_mutex));
            }
        }
    }

    BOOST_VERIFY(!pthread_mutex_unlock(&g_once_block_mutex));

    return true;
}

BOOST_LOG_API void once_block_sentry::commit() noexcept
{
    BOOST_VERIFY(!pthread_mutex_lock(&g_once_block_mutex));

    // The initializer executed successfully
    m_flag.status.store(once_block_flag::initialized, boost::memory_order_release);

    BOOST_VERIFY(!pthread_mutex_unlock(&g_once_block_mutex));
    BOOST_VERIFY(!pthread_cond_broadcast(&g_once_block_cond));
}

BOOST_LOG_API void once_block_sentry::rollback() noexcept
{
    BOOST_VERIFY(!pthread_mutex_lock(&g_once_block_mutex));

    // The initializer failed, marking the flag as if it hasn't run at all
    m_flag.status.store(once_block_flag::uninitialized, boost::memory_order_relaxed);

    BOOST_VERIFY(!pthread_mutex_unlock(&g_once_block_mutex));
    BOOST_VERIFY(!pthread_cond_broadcast(&g_once_block_cond));
}

} // namespace aux

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>

#else
#error Boost.Log: unsupported threading API
#endif

#endif // BOOST_LOG_NO_THREADS
