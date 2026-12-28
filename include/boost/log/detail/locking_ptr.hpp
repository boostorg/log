/*
 *          Copyright Andrey Semashev 2007 - 2015.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   locking_ptr.hpp
 * \author Andrey Semashev
 * \date   15.07.2009
 *
 * This header is the Boost.Log library implementation, see the library documentation
 * at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 */

#ifndef BOOST_LOG_DETAIL_LOCKING_PTR_HPP_INCLUDED_
#define BOOST_LOG_DETAIL_LOCKING_PTR_HPP_INCLUDED_

#include <cstddef>
#include <mutex> // try_to_lock_t
#include <boost/smart_ptr/shared_ptr.hpp>
#include <boost/log/detail/config.hpp>
#include <boost/log/detail/header.hpp>

#ifdef BOOST_HAS_PRAGMA_ONCE
#pragma once
#endif

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace aux {

//! A pointer type that locks the backend until it's destroyed
template< typename T, typename LockableT >
class locking_ptr
{
private:
    using this_type = locking_ptr;

public:
    //! Pointed type
    using element_type = T;

private:
    //! Lockable type
    using lockable_type = LockableT;

private:
    //! The pointer to the backend
    shared_ptr< element_type > m_element;
    //! Reference to the shared lock control object
    lockable_type* m_lock;

public:
    //! Default constructor
    locking_ptr() noexcept : m_lock(nullptr)
    {
    }
    //! Constructor
    locking_ptr(shared_ptr< element_type > const& p, lockable_type& l) : m_element(p), m_lock(&l)
    {
        m_lock->lock();
    }
    //! Constructor
    locking_ptr(shared_ptr< element_type > const& p, lockable_type& l, std::try_to_lock_t) : m_element(p), m_lock(&l)
    {
        if (!m_lock->try_lock())
        {
            m_element.reset();
            m_lock = nullptr;
        }
    }
    //! Copy constructor
    locking_ptr(locking_ptr const& that) : m_element(that.m_element), m_lock(that.m_lock)
    {
        if (m_lock)
            m_lock->lock();
    }
    //! Move constructor
    locking_ptr(this_type&& that) noexcept : m_lock(that.m_lock)
    {
        m_element.swap(that.m_element);
        that.m_lock = nullptr;
    }

    //! Destructor
    ~locking_ptr()
    {
        if (m_lock)
            m_lock->unlock();
    }

    //! Assignment
    locking_ptr& operator= (locking_ptr that) noexcept
    {
        this->swap(that);
        return *this;
    }

    //! Indirection
    element_type* operator-> () const noexcept { return m_element.get(); }
    //! Dereferencing
    element_type& operator* () const noexcept { return *m_element; }

    //! Accessor to the raw pointer
    element_type* get() const noexcept { return m_element.get(); }

    //! Checks for null pointer
    explicit operator bool () const noexcept { return !this->operator! (); }
    //! Checks for null pointer
    bool operator! () const noexcept { return !m_element; }

    //! Swaps two pointers
    void swap(locking_ptr& that) noexcept
    {
        m_element.swap(that.m_element);
        lockable_type* p = m_lock;
        m_lock = that.m_lock;
        that.m_lock = p;
    }
};

//! Free raw pointer getter to assist generic programming
template< typename T, typename LockableT >
inline T* get_pointer(locking_ptr< T, LockableT > const& p) noexcept
{
    return p.get();
}
//! Free swap operation
template< typename T, typename LockableT >
inline void swap(locking_ptr< T, LockableT >& left, locking_ptr< T, LockableT >& right) noexcept
{
    left.swap(right);
}

} // namespace aux

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>

#endif // BOOST_LOG_DETAIL_LOCKING_PTR_HPP_INCLUDED_
