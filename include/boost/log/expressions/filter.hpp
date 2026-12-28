/*
 *          Copyright Andrey Semashev 2007 - 2015.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   filter.hpp
 * \author Andrey Semashev
 * \date   13.07.2012
 *
 * The header contains a filter function object definition.
 */

#ifndef BOOST_LOG_EXPRESSIONS_FILTER_HPP_INCLUDED_
#define BOOST_LOG_EXPRESSIONS_FILTER_HPP_INCLUDED_

#include <utility>
#include <boost/log/detail/config.hpp>
#include <boost/log/attributes/attribute_value_set.hpp>
#include <boost/log/detail/light_function.hpp>
#include <boost/log/detail/header.hpp>

#ifdef BOOST_HAS_PRAGMA_ONCE
#pragma once
#endif

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

/*!
 * Log record filter function wrapper.
 */
class filter
{
public:
    //! Result type
    using result_type = bool;

private:
    //! Filter function type
    using filter_type = boost::log::aux::light_function< bool (attribute_value_set const&) >;

    //! Default filter, always returns \c true
    struct default_filter
    {
        using result_type = bool;
        result_type operator() (attribute_value_set const&) const { return true; }
    };

private:
    //! Filter function
    filter_type m_filter;

public:
    /*!
     * Default constructor. Creates a filter that always returns \c true.
     */
    filter() : m_filter(default_filter())
    {
    }
    /*!
     * Copy constructor
     */
    filter(filter const& that) : m_filter(that.m_filter)
    {
    }
    /*!
     * Move constructor. The moved-from filter is left in an unspecified state.
     */
    filter(filter&& that) noexcept : m_filter(std::move(that.m_filter))
    {
    }

    /*!
     * Initializing constructor. Creates a filter which will invoke the specified function object.
     */
    template< typename FunT >
    filter(FunT&& fun) : m_filter(std::forward< FunT >(fun))
    {
    }

    /*!
     * Move assignment. The moved-from filter is left in an unspecified state.
     */
    filter& operator= (filter&& that) noexcept
    {
        m_filter.swap(that.m_filter);
        return *this;
    }
    /*!
     * Copy assignment.
     */
    filter& operator= (filter const& that)
    {
        m_filter = that.m_filter;
        return *this;
    }
    /*!
     * Initializing assignment. Sets the specified function object to the filter.
     */
    template< typename FunT >
    filter& operator= (FunT const& fun)
    {
        filter(fun).swap(*this);
        return *this;
    }

    /*!
     * Filtering operator.
     *
     * \param values Attribute values of the log record.
     * \return \c true if the log record passes the filter, \c false otherwise.
     */
    result_type operator() (attribute_value_set const& values) const
    {
        return m_filter(values);
    }

    /*!
     * Resets the filter to the default. The default filter always returns \c true.
     */
    void reset()
    {
        m_filter = default_filter();
    }

    /*!
     * Swaps two filters
     */
    void swap(filter& that) noexcept
    {
        m_filter.swap(that.m_filter);
    }
};

inline void swap(filter& left, filter& right) noexcept
{
    left.swap(right);
}

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>

#endif // BOOST_LOG_EXPRESSIONS_FILTER_HPP_INCLUDED_
