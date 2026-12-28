/*
 *          Copyright Andrey Semashev 2007 - 2015.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   test_sink.hpp
 * \author Andrey Semashev
 * \date   18.03.2009
 *
 * \brief  This header contains a test sink frontend that is used through various tests.
 */

#ifndef BOOST_LOG_TESTS_TEST_SINK_HPP_INCLUDED_
#define BOOST_LOG_TESTS_TEST_SINK_HPP_INCLUDED_

#include <cstddef>
#include <map>
#include <boost/log/core/record_view.hpp>
#include <boost/log/attributes/attribute_name.hpp>
#include <boost/log/attributes/attribute_value_set.hpp>
#include <boost/log/sinks/sink.hpp>
#include <boost/log/expressions/filter.hpp>

//! A sink implementation for testing purpose
struct test_sink :
    public boost::log::sinks::sink
{
public:
    using attribute_values = boost::log::attribute_value_set;
    using record_type = boost::log::record_view;
    using filter_type = boost::log::filter;
    using key_type = attribute_values::key_type;

    struct key_type_order
    {
        using result_type = bool;

        result_type operator() (key_type const& left, key_type const& right) const
        {
            return left.id() < right.id();
        }
    };

    using attr_counters_map = std::map< key_type, std::size_t, key_type_order >;

public:
    filter_type m_filter;
    attr_counters_map m_consumed;
    std::size_t m_record_counter;

public:
    test_sink() : boost::log::sinks::sink(false), m_record_counter(0) {}

    void set_filter(filter_type const& f)
    {
        m_filter = f;
    }

    void reset_filter()
    {
        m_filter.reset();
    }

    bool will_consume(attribute_values const& attributes)
    {
        return m_filter(attributes);
    }

    void consume(record_type const& record)
    {
        ++m_record_counter;
        attribute_values::const_iterator
            it = record.attribute_values().begin(),
            end = record.attribute_values().end();
        for (; it != end; ++it)
            ++m_consumed[it->first];
    }

    void flush()
    {
    }

    void clear()
    {
        m_record_counter = 0;
        m_consumed.clear();
    }
};

#endif // BOOST_LOG_TESTS_TEST_SINK_HPP_INCLUDED_
