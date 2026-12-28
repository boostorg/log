/*
 *          Copyright Andrey Semashev 2007 - 2015.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   util_exception_handler.cpp
 * \author Andrey Semashev
 * \date   13.07.2009
 *
 * \brief  This header contains tests for the exception handler functional objects.
 */

#define BOOST_TEST_MODULE util_exception_handler

#include <string>
#include <typeinfo>
#include <stdexcept>
#include <boost/mpl/vector.hpp>
#include <boost/smart_ptr/scoped_ptr.hpp>
#include <boost/test/unit_test.hpp>
#include <boost/log/utility/exception_handler.hpp>

namespace logging = boost::log;

namespace {

    struct my_handler1
    {
        using result_type = void;

        std::type_info const*& m_exception_type;

        my_handler1(std::type_info const*& p) : m_exception_type(p) {}

        void operator() (std::exception&) const
        {
            m_exception_type = &typeid(std::exception);
        }
        void operator() (std::runtime_error&) const
        {
            m_exception_type = &typeid(std::runtime_error);
        }
    };

    struct my_handler2
    {
        using result_type = void;
        using exception_types = boost::mpl::vector< std::runtime_error, std::exception >::type;

        std::type_info const*& m_exception_type;

        explicit my_handler2(std::type_info const*& p) : m_exception_type(p) {}

        void operator() (std::exception&) const
        {
            m_exception_type = &typeid(std::exception);
        }
        void operator() (std::runtime_error&) const
        {
            m_exception_type = &typeid(std::runtime_error);
        }
    };

    struct my_handler1_nothrow
    {
        using result_type = void;

        std::type_info const*& m_exception_type;

        my_handler1_nothrow(std::type_info const*& p) : m_exception_type(p) {}

        void operator() (std::exception&) const
        {
            m_exception_type = &typeid(std::exception);
        }
        void operator() (std::runtime_error&) const
        {
            m_exception_type = &typeid(std::runtime_error);
        }
        void operator() () const
        {
            m_exception_type = &typeid(void);
        }
    };

    struct my_handler2_nothrow
    {
        using result_type = void;
        using exception_types = boost::mpl::vector< std::runtime_error, std::exception >::type;

        std::type_info const*& m_exception_type;

        explicit my_handler2_nothrow(std::type_info const*& p) : m_exception_type(p) {}

        void operator() (std::exception&) const
        {
            m_exception_type = &typeid(std::exception);
        }
        void operator() (std::runtime_error&) const
        {
            m_exception_type = &typeid(std::runtime_error);
        }
        void operator() () const
        {
            m_exception_type = &typeid(void);
        }
    };

    struct my_exception {};

    struct my_function0
    {
        struct impl_base
        {
            virtual ~impl_base() {}
            virtual void invoke() = 0;
        };

        template< typename T >
        struct impl : public impl_base
        {
            T m_fun;

            explicit impl(T const& fun) : m_fun(fun) {}
            void invoke() { m_fun(); }
        };

    private:
        boost::scoped_ptr< impl_base > m_impl;

    public:
        template< typename T >
        my_function0& operator= (T const& fun)
        {
            m_impl.reset(new impl< T >(fun));
            return *this;
        }

        void operator() () const
        {
            m_impl->invoke();
        }
    };

} // namespace

// Tests for handler with explicit exception types specification
BOOST_AUTO_TEST_CASE(explicit_exception_types)
{
    std::type_info const* exception_type = 0;
    my_function0 handler;
    handler = logging::make_exception_handler<
        std::runtime_error,
        std::exception
    >(my_handler1(exception_type));

    try
    {
        throw std::runtime_error("error");
    }
    catch (...)
    {
        handler();
    }
    BOOST_REQUIRE(exception_type != 0);
    BOOST_CHECK(*exception_type == typeid(std::runtime_error));
    exception_type = 0;

    try
    {
        throw std::logic_error("error");
    }
    catch (...)
    {
        handler();
    }
    BOOST_REQUIRE(exception_type != 0);
    BOOST_CHECK(*exception_type == typeid(std::exception));
    exception_type = 0;

    try
    {
        throw my_exception();
    }
    catch (...)
    {
        BOOST_CHECK_THROW(handler(), my_exception);
    }
    BOOST_REQUIRE(exception_type == 0);

    // Verify that exception types are checked in the specified order
    handler = logging::make_exception_handler<
        std::exception,
        std::runtime_error
    >(my_handler1(exception_type));

    try
    {
        throw std::runtime_error("error");
    }
    catch (...)
    {
        handler();
    }
    BOOST_REQUIRE(exception_type != 0);
    BOOST_CHECK(*exception_type == typeid(std::exception));
    exception_type = 0;
}

// Tests for handler with explicit exception types specification (no-throw version)
BOOST_AUTO_TEST_CASE(explicit_exception_types_nothrow)
{
    std::type_info const* exception_type = 0;
    my_function0 handler;
    handler = logging::make_exception_handler<
        std::runtime_error,
        std::exception
    >(my_handler1_nothrow(exception_type), std::nothrow);

    try
    {
        throw std::runtime_error("error");
    }
    catch (...)
    {
        handler();
    }
    BOOST_REQUIRE(exception_type != 0);
    BOOST_CHECK(*exception_type == typeid(std::runtime_error));
    exception_type = 0;

    try
    {
        throw std::logic_error("error");
    }
    catch (...)
    {
        handler();
    }
    BOOST_REQUIRE(exception_type != 0);
    BOOST_CHECK(*exception_type == typeid(std::exception));
    exception_type = 0;

    try
    {
        throw my_exception();
    }
    catch (...)
    {
        BOOST_CHECK_NO_THROW(handler());
    }
    BOOST_REQUIRE(exception_type != 0);
    BOOST_CHECK(*exception_type == typeid(void));
    exception_type = 0;

    // Verify that exception types are checked in the specified order
    handler = logging::make_exception_handler<
        std::exception,
        std::runtime_error
    >(my_handler1_nothrow(exception_type), std::nothrow);

    try
    {
        throw std::runtime_error("error");
    }
    catch (...)
    {
        handler();
    }
    BOOST_REQUIRE(exception_type != 0);
    BOOST_CHECK(*exception_type == typeid(std::exception));
    exception_type = 0;
}

// Tests for handler with self-contained exception types
BOOST_AUTO_TEST_CASE(self_contained_exception_types)
{
    std::type_info const* exception_type = 0;
    my_function0 handler;
    handler = logging::make_exception_handler(my_handler2(exception_type));

    try
    {
        throw std::runtime_error("error");
    }
    catch (...)
    {
        handler();
    }
    BOOST_REQUIRE(exception_type != 0);
    BOOST_CHECK(*exception_type == typeid(std::runtime_error));
    exception_type = 0;

    try
    {
        throw std::logic_error("error");
    }
    catch (...)
    {
        handler();
    }
    BOOST_REQUIRE(exception_type != 0);
    BOOST_CHECK(*exception_type == typeid(std::exception));
    exception_type = 0;

    try
    {
        throw my_exception();
    }
    catch (...)
    {
        BOOST_CHECK_THROW(handler(), my_exception);
    }
    BOOST_REQUIRE(exception_type == 0);
}

// Tests for handler with self-contained exception types (no-throw version)
BOOST_AUTO_TEST_CASE(self_contained_exception_types_nothrow)
{
    std::type_info const* exception_type = 0;
    my_function0 handler;
    handler = logging::make_exception_handler(my_handler2_nothrow(exception_type), std::nothrow);

    try
    {
        throw std::runtime_error("error");
    }
    catch (...)
    {
        handler();
    }
    BOOST_REQUIRE(exception_type != 0);
    BOOST_CHECK(*exception_type == typeid(std::runtime_error));
    exception_type = 0;

    try
    {
        throw std::logic_error("error");
    }
    catch (...)
    {
        handler();
    }
    BOOST_REQUIRE(exception_type != 0);
    BOOST_CHECK(*exception_type == typeid(std::exception));
    exception_type = 0;

    try
    {
        throw my_exception();
    }
    catch (...)
    {
        BOOST_CHECK_NO_THROW(handler());
    }
    BOOST_REQUIRE(exception_type != 0);
    BOOST_CHECK(*exception_type == typeid(void));
    exception_type = 0;
}
