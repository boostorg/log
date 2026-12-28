/*
 *          Copyright Andrey Semashev 2007 - 2015.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   core.cpp
 * \author Andrey Semashev
 * \date   08.02.2009
 *
 * \brief  This header contains tests for the logging core.
 */

#define BOOST_TEST_MODULE core

#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <boost/smart_ptr/shared_ptr.hpp>
#include <boost/test/unit_test.hpp>
#include <boost/log/core/core.hpp>
#include <boost/log/attributes/constant.hpp>
#include <boost/log/attributes/attribute_set.hpp>
#include <boost/log/attributes/attribute_value_set.hpp>
#include <boost/log/expressions.hpp>
#include <boost/log/sinks/sink.hpp>
#include <boost/log/core/record.hpp>
#ifndef BOOST_LOG_NO_THREADS
#include <thread>
#endif // BOOST_LOG_NO_THREADS
#include "char_definitions.hpp"
#include "test_sink.hpp"

namespace logging = boost::log;
namespace attrs = logging::attributes;
namespace sinks = logging::sinks;
namespace expr = logging::expressions;

// The test checks that message filtering works
BOOST_AUTO_TEST_CASE(filtering)
{
    using attr_set = logging::attribute_set;
    using core = logging::core;
    using record_type = logging::record;
    using data = test_data< char >;

    attrs::constant< int > attr1(10);
    attrs::constant< double > attr2(5.5);

    attr_set set1;
    set1[data::attr1()] = attr1;
    set1[data::attr2()] = attr2;

    boost::shared_ptr< core > core_ptr = core::get();
    boost::shared_ptr< test_sink > sink(new test_sink());
    core_ptr->add_sink(sink);

    // No filtering at all
    {
        record_type rec = core_ptr->open_record(set1);
        BOOST_REQUIRE(rec);
        core_ptr->push_record(std::move(rec));
        BOOST_CHECK_EQUAL(sink->m_record_counter, 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr1()], 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr2()], 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr3()], 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr4()], 0UL);
        sink->clear();
    }

    // Core-level filtering
    {
        core_ptr->set_filter(expr::has_attr(data::attr3()));
        record_type rec = core_ptr->open_record(set1);
        BOOST_CHECK(!rec);
        BOOST_CHECK_EQUAL(sink->m_record_counter, 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr1()], 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr2()], 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr3()], 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr4()], 0UL);
        sink->clear();
    }
    {
        core_ptr->set_filter(expr::has_attr(data::attr2()));
        record_type rec = core_ptr->open_record(set1);
        BOOST_REQUIRE(rec);
        core_ptr->push_record(std::move(rec));
        BOOST_CHECK_EQUAL(sink->m_record_counter, 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr1()], 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr2()], 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr3()], 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr4()], 0UL);
        sink->clear();
    }

    // Sink-level filtering
    {
        core_ptr->reset_filter();
        sink->set_filter(expr::has_attr(data::attr2()));
        record_type rec = core_ptr->open_record(set1);
        BOOST_REQUIRE(rec);
        core_ptr->push_record(std::move(rec));
        BOOST_CHECK_EQUAL(sink->m_record_counter, 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr1()], 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr2()], 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr3()], 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr4()], 0UL);
        sink->clear();
    }
    {
        sink->set_filter(expr::has_attr(data::attr3()));
        record_type rec = core_ptr->open_record(set1);
        BOOST_CHECK(!rec);
        BOOST_CHECK_EQUAL(sink->m_record_counter, 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr1()], 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr2()], 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr3()], 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr4()], 0UL);
        sink->clear();
        sink->reset_filter();
    }
    // Only one sink of the two accepts the record
    {
        sink->set_filter(expr::has_attr(data::attr2()));

        boost::shared_ptr< test_sink > sink2(new test_sink());
        core_ptr->add_sink(sink2);
        sink2->set_filter(expr::has_attr(data::attr3()));

        record_type rec = core_ptr->open_record(set1);
        BOOST_REQUIRE(rec);
        core_ptr->push_record(std::move(rec));

        BOOST_CHECK_EQUAL(sink->m_record_counter, 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr1()], 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr2()], 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr3()], 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr4()], 0UL);
        sink->clear();

        BOOST_CHECK_EQUAL(sink2->m_record_counter, 0UL);
        BOOST_CHECK_EQUAL(sink2->m_consumed[data::attr1()], 0UL);
        BOOST_CHECK_EQUAL(sink2->m_consumed[data::attr2()], 0UL);
        BOOST_CHECK_EQUAL(sink2->m_consumed[data::attr3()], 0UL);
        BOOST_CHECK_EQUAL(sink2->m_consumed[data::attr4()], 0UL);
        core_ptr->remove_sink(sink2);
    }

    core_ptr->remove_sink(sink);
    core_ptr->reset_filter();
}

#ifndef BOOST_LOG_NO_THREADS
namespace {

    //! A test routine that runs in a separate thread
    void thread_attributes_test()
    {
        using data = test_data< char >;
        using core = logging::core;
        using record_type = logging::record;
        using attr_set = logging::attribute_set;
        attrs::constant< short > attr4(255);

        boost::shared_ptr< core > core_ptr = core::get();
        core_ptr->add_thread_attribute(data::attr4(), attr4);

        attr_set set1;
        record_type rec = core_ptr->open_record(set1);
        BOOST_CHECK(rec);
        if (rec)
            core_ptr->push_record(std::move(rec));
    }

} // namespace
#endif // BOOST_LOG_NO_THREADS

// The test checks that global and thread-specific attributes work
BOOST_AUTO_TEST_CASE(attributes)
{
    using attr_set = logging::attribute_set;
    using core = logging::core;
    using record_type = logging::record;
    using data = test_data< char >;

    attrs::constant< int > attr1(10);
    attrs::constant< double > attr2(5.5);
    attrs::constant< std::string > attr3("Hello, world!");

    attr_set set1;
    set1[data::attr1()] = attr1;

    boost::shared_ptr< core > core_ptr = core::get();
    boost::shared_ptr< test_sink > sink(new test_sink());
    core_ptr->add_sink(sink);

    attr_set::iterator it_global = core_ptr->add_global_attribute(data::attr2(), attr2).first;
    attr_set::iterator it_thread = core_ptr->add_thread_attribute(data::attr3(), attr3).first;

    {
        attr_set glob = core_ptr->get_global_attributes();
        BOOST_CHECK_EQUAL(glob.size(), 1UL);
        BOOST_CHECK_EQUAL(glob.count(data::attr2()), 1UL);

        attr_set thr = core_ptr->get_thread_attributes();
        BOOST_CHECK_EQUAL(thr.size(), 1UL);
        BOOST_CHECK_EQUAL(thr.count(data::attr3()), 1UL);
    }
    {
        record_type rec = core_ptr->open_record(set1);
        BOOST_REQUIRE(rec);
        core_ptr->push_record(std::move(rec));
        BOOST_CHECK_EQUAL(sink->m_record_counter, 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr1()], 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr2()], 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr3()], 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr4()], 0UL);
        sink->clear();
    }
#ifndef BOOST_LOG_NO_THREADS
    {
        std::thread th(&thread_attributes_test);
        th.join();
        BOOST_CHECK_EQUAL(sink->m_record_counter, 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr1()], 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr2()], 1UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr3()], 0UL);
        BOOST_CHECK_EQUAL(sink->m_consumed[data::attr4()], 1UL);
        sink->clear();

        // Thread-specific attributes must not interfere
        attr_set thr = core_ptr->get_thread_attributes();
        BOOST_CHECK_EQUAL(thr.size(), 1UL);
        BOOST_CHECK_EQUAL(thr.count(data::attr3()), 1UL);
    }
#endif // BOOST_LOG_NO_THREADS

    core_ptr->remove_global_attribute(it_global);
    core_ptr->remove_thread_attribute(it_thread);
    core_ptr->remove_sink(sink);
}
