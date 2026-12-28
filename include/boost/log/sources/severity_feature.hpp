/*
 *          Copyright Andrey Semashev 2007 - 2015.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   severity_feature.hpp
 * \author Andrey Semashev
 * \date   08.03.2007
 *
 * The header contains implementation of a severity level support feature.
 */

#ifndef BOOST_LOG_SOURCES_SEVERITY_FEATURE_HPP_INCLUDED_
#define BOOST_LOG_SOURCES_SEVERITY_FEATURE_HPP_INCLUDED_

#include <cstdint>
#include <utility>
#include <boost/core/invoke_swap.hpp>
#include <boost/smart_ptr/intrusive_ptr.hpp>
#include <boost/type_traits/is_nothrow_move_constructible.hpp>
#include <boost/log/detail/config.hpp>
#include <boost/log/detail/locks.hpp>
#include <boost/log/detail/default_attribute_names.hpp>
#include <boost/log/attributes/attribute.hpp>
#include <boost/log/attributes/attribute_cast.hpp>
#include <boost/log/attributes/attribute_value_impl.hpp>
#include <boost/log/utility/strictest_lock.hpp>
#include <boost/log/utility/type_dispatch/type_dispatcher.hpp>
#include <boost/log/keywords/severity.hpp>
#include <boost/log/core/record.hpp>
#include <boost/log/detail/header.hpp>

#ifdef BOOST_HAS_PRAGMA_ONCE
#pragma once
#endif

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace sources {

namespace aux {

//! The method returns the storage for severity level for the current thread
BOOST_LOG_API std::uintmax_t& get_severity_level();

//! Severity level attribute implementation
template< typename LevelT >
class severity_level :
    public attribute
{
private:
    using this_type = severity_level;

public:
    //! Stored level type
    using value_type = LevelT;
    static_assert(sizeof(value_type) <= sizeof(std::uintmax_t), "Boost.Log: Unsupported severity level type, the severity level must fit into uintmax_t");

protected:
    //! Factory implementation
    class BOOST_SYMBOL_VISIBLE impl :
        public attribute_value::impl
    {
    public:
        //! The method dispatches the value to the given object
        bool dispatch(type_dispatcher& dispatcher) override
        {
            type_dispatcher::callback< value_type > callback = dispatcher.get_callback< value_type >();
            if (callback)
            {
                callback(reinterpret_cast< value_type const& >(get_severity_level()));
                return true;
            }
            else
                return false;
        }

        //! The method is called when the attribute value is passed to another thread
        intrusive_ptr< attribute_value::impl > detach_from_thread() override
        {
#if !defined(BOOST_LOG_NO_THREADS)
            return new attributes::attribute_value_impl< value_type >(
                reinterpret_cast< value_type const& >(get_severity_level()));
#else
            // With multithreading disabled we may safely return this here. This method will not be called anyway.
            return this;
#endif
        }
    };

public:
    //! Default constructor
    severity_level() : attribute(new impl())
    {
    }
    //! Copy constructor
    severity_level(severity_level const& that) noexcept : attribute(static_cast< attribute const& >(that))
    {
    }
    //! Move constructor
    severity_level(severity_level&& that) noexcept : attribute(std::move(static_cast< attribute& >(that)))
    {
    }
    //! Constructor for casting support
    explicit severity_level(attributes::cast_source const& source) :
        attribute(source.as< impl >())
    {
    }

    /*!
     * Copy assignment
     */
    severity_level& operator= (const severity_level& that) noexcept
    {
        attribute::operator= (static_cast< attribute const& >(that));
        return *this;
    }

    /*!
     * Move assignment
     */
    severity_level& operator= (severity_level&& that) noexcept
    {
        this->swap(that);
        return *this;
    }

    //! The method sets the actual level
    void set_value(value_type level)
    {
        reinterpret_cast< value_type& >(get_severity_level()) = level;
    }
};

} // namespace aux

/*!
 * \brief Severity level feature implementation
 */
template< typename BaseT, typename LevelT = int >
class basic_severity_logger :
    public BaseT
{
private:
    //! Base type
    using base_type = BaseT;
    using this_type = basic_severity_logger;

public:
    //! Character type
    using char_type = typename base_type::char_type;
    //! Final type
    using final_type = typename base_type::final_type;
    //! Threading model being used
    using threading_model = typename base_type::threading_model;

    //! Severity level type
    using severity_level = LevelT;
    //! Severity attribute type
    using severity_attribute = aux::severity_level< severity_level >;

#if defined(BOOST_LOG_DOXYGEN_PASS)
    //! Lock requirement for the \c open_record_unlocked method
    using open_record_lock = typename strictest_lock<
        typename base_type::open_record_lock,
        no_lock< threading_model >
    >::type;
#endif // defined(BOOST_LOG_DOXYGEN_PASS)

    //! Lock requirement for the \c swap_unlocked method
    using swap_lock = typename strictest_lock<
        typename base_type::swap_lock,
#ifndef BOOST_LOG_NO_THREADS
        boost::log::aux::multiple_unique_lock2< threading_model, threading_model >
#else
        no_lock< threading_model >
#endif // !defined(BOOST_LOG_NO_THREADS)
    >::type;

private:
    //! Default severity
    severity_level m_default_severity;
    //! Severity attribute
    severity_attribute m_severity_attr;

public:
    /*!
     * Default constructor. The constructed logger will have a severity attribute registered.
     * The default level for log records will be 0.
     */
    basic_severity_logger() :
        base_type(),
        m_default_severity(static_cast< severity_level >(0))
    {
        base_type::add_attribute_unlocked(boost::log::aux::default_attribute_names::severity(), m_severity_attr);
    }
    /*!
     * Copy constructor
     */
    basic_severity_logger(basic_severity_logger const& that) :
        base_type(static_cast< base_type const& >(that)),
        m_default_severity(that.m_default_severity),
        m_severity_attr(that.m_severity_attr)
    {
        // Our attributes must refer to our severity attribute
        base_type::attributes()[boost::log::aux::default_attribute_names::severity()] = m_severity_attr;
    }
    /*!
     * Move constructor
     */
    basic_severity_logger(basic_severity_logger&& that) noexcept(boost::is_nothrow_move_constructible< base_type >::value &&
                                                                                      boost::is_nothrow_move_constructible< severity_level >::value &&
                                                                                      boost::is_nothrow_move_constructible< severity_attribute >::value) :
        base_type(std::move(static_cast< base_type& >(that))),
        m_default_severity(std::move(that.m_default_severity)),
        m_severity_attr(std::move(that.m_severity_attr))
    {
    }
    /*!
     * Constructor with named arguments. Allows to setup the default level for log records.
     *
     * \param args A set of named arguments. The following arguments are supported:
     *             \li \c severity - default severity value
     */
    template< typename ArgsT >
    explicit basic_severity_logger(ArgsT const& args) :
        base_type(args),
        m_default_severity(args[keywords::severity | severity_level()])
    {
        base_type::add_attribute_unlocked(boost::log::aux::default_attribute_names::severity(), m_severity_attr);
    }

    /*!
     * Default severity value getter
     */
    severity_level default_severity() const { return m_default_severity; }

protected:
    /*!
     * Severity attribute accessor
     */
    severity_attribute const& get_severity_attribute() const { return m_severity_attr; }

    /*!
     * Unlocked \c open_record
     */
    template< typename ArgsT >
    record open_record_unlocked(ArgsT const& args)
    {
        m_severity_attr.set_value(args[keywords::severity | m_default_severity]);
        return base_type::open_record_unlocked(args);
    }

    //! Unlocked \c swap
    void swap_unlocked(basic_severity_logger& that)
    {
        base_type::swap_unlocked(static_cast< base_type& >(that));
        boost::core::invoke_swap(m_default_severity, that.m_default_severity);
        m_severity_attr.swap(that.m_severity_attr);
    }
};

/*!
 * \brief Severity level support feature
 *
 * The logger with this feature registers a special attribute with an integral value type on construction.
 * This attribute will provide severity level for each log record being made through the logger.
 * The severity level can be omitted on logging record construction, in which case the default
 * level will be used. The default level can also be customized by passing it to the logger constructor.
 *
 * The type of the severity level attribute can be specified as a template parameter for the feature
 * template. By default, \c int will be used.
 */
template< typename LevelT = int >
struct severity
{
    template< typename BaseT >
    struct apply
    {
        using type = basic_severity_logger<
            BaseT,
            LevelT
        >;
    };
};

} // namespace sources

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

//! The macro allows to put a record with a specific severity level into log
#define BOOST_LOG_STREAM_SEV(logger, lvl)\
    BOOST_LOG_STREAM_WITH_PARAMS((logger), (::boost::log::keywords::severity = (lvl)))

#ifndef BOOST_LOG_NO_SHORTHAND_NAMES

//! An equivalent to BOOST_LOG_STREAM_SEV(logger, lvl)
#define BOOST_LOG_SEV(logger, lvl) BOOST_LOG_STREAM_SEV(logger, lvl)

#endif // BOOST_LOG_NO_SHORTHAND_NAMES

#include <boost/log/detail/footer.hpp>

#endif // BOOST_LOG_SOURCES_SEVERITY_FEATURE_HPP_INCLUDED_
