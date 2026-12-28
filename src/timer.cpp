/*
 *          Copyright Andrey Semashev 2007 - 2015.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   timer.cpp
 * \author Andrey Semashev
 * \date   02.12.2007
 *
 * \brief  This header is the Boost.Log library implementation, see the library documentation
 *         at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 */

#include <boost/log/detail/config.hpp>
#include <boost/log/attributes/timer.hpp>
#include <boost/log/attributes/attribute_value_impl.hpp>

#if defined(BOOST_WINDOWS)

#include <cstdint>
#if !defined(BOOST_LOG_NO_THREADS)
#include <mutex>
#endif
#include <windows.h>
#include <boost/assert.hpp>
#include <boost/log/detail/header.hpp>

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace attributes {

//! Factory implementation
class BOOST_SYMBOL_VISIBLE timer::impl :
    public attribute::impl
{
private:
#if !defined(BOOST_LOG_NO_THREADS)
    //! Synchronization mutex type
    using mutex_type = std::mutex;
    //! Synchronization mutex
    mutex_type m_mutex;
#endif
    //! Frequency factor for calculating duration
    double m_frequency_factor;
    //! Last value of the performance counter
    std::uint64_t m_last_counter;
    //! Elapsed time duration, in microseconds
    std::uint64_t m_duration;

public:
    //! Constructor
    impl() : m_duration(0)
    {
        LARGE_INTEGER li;
        QueryPerformanceFrequency(&li);
        BOOST_ASSERT(li.QuadPart != 0LL);
        m_frequency_factor = 1000000.0 / static_cast< double >(li.QuadPart);

        QueryPerformanceCounter(&li);
        m_last_counter = static_cast< std::uint64_t >(li.QuadPart);
    }

    //! The method returns the actual attribute value. It must not return nullptr.
    attribute_value get_value()
    {
        std::uint64_t duration;
        {
            BOOST_LOG_EXPR_IF_MT(std::lock_guard< mutex_type > lock(m_mutex);)

            LARGE_INTEGER li;
            QueryPerformanceCounter(&li);
            const std::uint64_t counter = static_cast< std::uint64_t >(li.QuadPart);
            const std::uint64_t counts = counter - m_last_counter;
            m_last_counter = counter;
            duration = m_duration + static_cast< std::uint64_t >(counts * m_frequency_factor);
            m_duration = duration;
        }

        return attribute_value(new attribute_value_impl< value_type >(boost::posix_time::microseconds(duration)));
    }
};

//! Constructor
timer::timer() : attribute(new impl())
{
}

//! Constructor for casting support
timer::timer(cast_source const& source) : attribute(source.as< impl >())
{
}

} // namespace attributes

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>

#else // defined(BOOST_WINDOWS)

#include <boost/log/detail/header.hpp>

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace attributes {

//! Factory implementation
class BOOST_SYMBOL_VISIBLE timer::impl :
    public attribute::impl
{
public:
    //! Time type
    using time_type = utc_time_traits::time_type;

private:
    //! Base time point
    const time_type m_base_time_point;

public:
    /*!
     * Constructor. Starts time counting.
     */
    impl() : m_base_time_point(utc_time_traits::get_clock()) {}

    attribute_value get_value() override
    {
        return attribute_value(new attribute_value_impl< value_type >(
            utc_time_traits::get_clock() - m_base_time_point));
    }
};

//! Constructor
timer::timer() : attribute(new impl())
{
}

//! Constructor for casting support
timer::timer(cast_source const& source) : attribute(source.as< impl >())
{
}

} // namespace attributes

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>

#endif // defined(BOOST_WINDOWS)
