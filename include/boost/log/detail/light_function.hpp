/*
 *          Copyright Andrey Semashev 2007 - 2015.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   light_function.hpp
 * \author Andrey Semashev
 * \date   20.06.2010
 *
 * \brief  This header is the Boost.Log library impl, see the library documentation
 *         at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 *
 * The file contains a lightweight alternative of Boost.Function. It does not provide all
 * features of Boost.Function but doesn't introduce dependency on Boost.Bind.
 */

#ifndef BOOST_LOG_DETAIL_LIGHT_FUNCTION_HPP_INCLUDED_
#define BOOST_LOG_DETAIL_LIGHT_FUNCTION_HPP_INCLUDED_

#include <cstddef>
#include <utility>
#include <boost/log/detail/config.hpp>
#include <boost/type_traits/remove_cv.hpp>
#include <boost/type_traits/remove_reference.hpp>
#include <boost/log/detail/header.hpp>

#ifdef BOOST_HAS_PRAGMA_ONCE
#pragma once
#endif

#ifndef BOOST_LOG_LIGHT_FUNCTION_LIMIT
#define BOOST_LOG_LIGHT_FUNCTION_LIMIT 2
#endif

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace aux {


template< typename SignatureT >
class light_function;


template< typename ResultT, typename... ArgsT >
class light_function< ResultT (ArgsT...) >
{
private:
    using this_type = light_function;

public:
    using result_type = ResultT;

private:
    struct impl_base
    {
        using invoke_type = result_type (*)(void*, ArgsT...);
        const invoke_type invoke;

        using clone_type = impl_base* (*)(const void*);
        const clone_type clone;

        using destroy_type = void (*)(void*);
        const destroy_type destroy;

        impl_base(invoke_type inv, clone_type cl, destroy_type dstr) : invoke(inv), clone(cl), destroy(dstr)
        {
        }

        impl_base(impl_base const&) = delete;
        impl_base& operator= (impl_base const&) = delete;
    };

    template< typename FunT >
    class impl :
        public impl_base
    {
    private:
        using this_type = impl< FunT >;

    private:
        FunT m_Function;

    public:
        explicit impl(FunT const& fun) :
            impl_base(&this_type::invoke_impl, &this_type::clone_impl, &this_type::destroy_impl),
            m_Function(fun)
        {
        }

        explicit impl(FunT&& fun) :
            impl_base(&this_type::invoke_impl, &this_type::clone_impl, &this_type::destroy_impl),
            m_Function(std::move(fun))
        {
        }

        impl(impl const&) = delete;
        impl& operator= (impl const&) = delete;

        static void destroy_impl(void* self)
        {
            delete static_cast< impl* >(static_cast< impl_base* >(self));
        }
        static impl_base* clone_impl(const void* self)
        {
            return new impl(static_cast< const impl* >(static_cast< const impl_base* >(self))->m_Function);
        }
        static result_type invoke_impl(void* self, ArgsT... args)
        {
            return static_cast< impl* >(static_cast< impl_base* >(self))->m_Function(args...);
        }
    };

private:
    impl_base* m_pImpl;

public:
    constexpr light_function() noexcept : m_pImpl(nullptr)
    {
    }
    light_function(this_type const& that)
    {
        if (that.m_pImpl)
            m_pImpl = that.m_pImpl->clone(that.m_pImpl);
        else
            m_pImpl = nullptr;
    }

    light_function(this_type&& that) noexcept
    {
        m_pImpl = that.m_pImpl;
        that.m_pImpl = nullptr;
    }

    template< typename FunT >
    light_function(FunT&& fun) :
        m_pImpl(new impl< typename remove_cv< typename remove_reference< FunT >::type >::type >(std::forward< FunT >(fun)))
    {
    }

    //! Constructor from nullptr
    constexpr light_function(std::nullptr_t) noexcept :
        m_pImpl(nullptr)
    {
    }
    ~light_function()
    {
        clear();
    }

    light_function& operator= (this_type&& that) noexcept
    {
        this->swap(that);
        return *this;
    }
    light_function& operator= (this_type const& that)
    {
        light_function tmp = static_cast< this_type const& >(that);
        this->swap(tmp);
        return *this;
    }
    //! Assignment of nullptr
    light_function& operator= (std::nullptr_t)
    {
        clear();
        return *this;
    }
    template< typename FunT >
    light_function& operator= (FunT&& fun)
    {
        light_function tmp(std::forward< FunT >(fun));
        this->swap(tmp);
        return *this;
    }

    result_type operator() (ArgsT... args) const
    {
        return m_pImpl->invoke(m_pImpl, args...);
    }

    explicit operator bool () const noexcept { return !this->operator! (); }
    bool operator! () const noexcept { return (m_pImpl == nullptr); }
    bool empty() const noexcept { return (m_pImpl == nullptr); }
    void clear() noexcept
    {
        if (m_pImpl)
        {
            m_pImpl->destroy(m_pImpl);
            m_pImpl = nullptr;
        }
    }

    void swap(this_type& that) noexcept
    {
        impl_base* p = m_pImpl;
        m_pImpl = that.m_pImpl;
        that.m_pImpl = p;
    }
};

template< typename... ArgsT >
class light_function< void (ArgsT...) >
{
private:
    using this_type = light_function;

public:
    using result_type = void;

private:
    struct impl_base
    {
        using invoke_type = void (*)(void*, ArgsT...);
        const invoke_type invoke;

        using clone_type = impl_base* (*)(const void*);
        const clone_type clone;

        using destroy_type = void (*)(void*);
        const destroy_type destroy;

        impl_base(invoke_type inv, clone_type cl, destroy_type dstr) : invoke(inv), clone(cl), destroy(dstr)
        {
        }

        impl_base(impl_base const&) = delete;
        impl_base& operator= (impl_base const&) = delete;
    };

    template< typename FunT >
    class impl :
        public impl_base
    {
        using this_type = impl< FunT >;

        FunT m_Function;

    public:
        explicit impl(FunT const& fun) :
            impl_base(&this_type::invoke_impl, &this_type::clone_impl, &this_type::destroy_impl),
            m_Function(fun)
        {
        }

        explicit impl(FunT&& fun) :
            impl_base(&this_type::invoke_impl, &this_type::clone_impl, &this_type::destroy_impl),
            m_Function(std::move(fun))
        {
        }

        impl(impl const&) = delete;
        impl& operator= (impl const&) = delete;

        static void destroy_impl(void* self)
        {
            delete static_cast< impl* >(static_cast< impl_base* >(self));
        }
        static impl_base* clone_impl(const void* self)
        {
            return new impl(static_cast< const impl* >(static_cast< const impl_base* >(self))->m_Function);
        }
        static result_type invoke_impl(void* self, ArgsT... args)
        {
            static_cast< impl* >(static_cast< impl_base* >(self))->m_Function(args...);
        }
    };

private:
    impl_base* m_pImpl;

public:
    constexpr light_function() noexcept : m_pImpl(nullptr)
    {
    }
    light_function(this_type const& that)
    {
        if (that.m_pImpl)
            m_pImpl = that.m_pImpl->clone(that.m_pImpl);
        else
            m_pImpl = nullptr;
    }
    light_function(this_type&& that) noexcept
    {
        m_pImpl = that.m_pImpl;
        that.m_pImpl = nullptr;
    }

    template< typename FunT >
    light_function(FunT&& fun) :
        m_pImpl(new impl< typename remove_cv< typename remove_reference< FunT >::type >::type >(std::forward< FunT >(fun)))
    {
    }

    //! Constructor from nullptr
    constexpr light_function(std::nullptr_t) noexcept :
        m_pImpl(nullptr)
    {
    }
    ~light_function()
    {
        clear();
    }

    light_function& operator= (this_type&& that) noexcept
    {
        this->swap(that);
        return *this;
    }
    light_function& operator= (this_type const& that)
    {
        light_function tmp = static_cast< this_type const& >(that);
        this->swap(tmp);
        return *this;
    }
    //! Assignment of nullptr
    light_function& operator= (std::nullptr_t)
    {
        clear();
        return *this;
    }
    template< typename FunT >
    light_function& operator= (FunT&& fun)
    {
        light_function tmp(std::forward< FunT >(fun));
        this->swap(tmp);
        return *this;
    }

    result_type operator() (ArgsT... args) const
    {
        m_pImpl->invoke(m_pImpl, args...);
    }

    explicit operator bool () const noexcept { return !this->operator! (); }
    bool operator! () const noexcept { return (m_pImpl == nullptr); }
    bool empty() const noexcept { return (m_pImpl == nullptr); }
    void clear() noexcept
    {
        if (m_pImpl)
        {
            m_pImpl->destroy(m_pImpl);
            m_pImpl = nullptr;
        }
    }

    void swap(this_type& that) noexcept
    {
        impl_base* p = m_pImpl;
        m_pImpl = that.m_pImpl;
        that.m_pImpl = p;
    }
};


template< typename SignatureT >
inline void swap(light_function< SignatureT >& left, light_function< SignatureT >& right)
{
    left.swap(right);
}

} // namespace aux

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>

#endif // BOOST_LOG_DETAIL_LIGHT_FUNCTION_HPP_INCLUDED_
