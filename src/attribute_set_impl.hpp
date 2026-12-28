/*
 *          Copyright Andrey Semashev 2007 - 2020.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   attribute_set_impl.hpp
 * \author Andrey Semashev
 * \date   03.07.2010
 *
 * \brief  This header is the Boost.Log library implementation, see the library documentation
 *         at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 */

#ifndef BOOST_LOG_ATTRIBUTE_SET_IMPL_HPP_INCLUDED_
#define BOOST_LOG_ATTRIBUTE_SET_IMPL_HPP_INCLUDED_

#include <boost/log/detail/config.hpp>
#include <cstddef>
#include <new>
#include <memory>
#include <limits>
#include <utility>
#include <algorithm>
#include <boost/assert.hpp>
#include <boost/intrusive/options.hpp>
#include <boost/intrusive/list.hpp>
#include <boost/intrusive/link_mode.hpp>
#include <boost/intrusive/derivation_value_traits.hpp>
#include <boost/log/attributes/attribute_set.hpp>
#include <boost/log/detail/header.hpp>

#ifndef BOOST_LOG_HASH_TABLE_SIZE_LOG
// Hash table size will be 2 ^ this value
#define BOOST_LOG_HASH_TABLE_SIZE_LOG 4
#endif

#ifndef BOOST_LOG_ATTRIBUTE_SET_MAX_POOL_SIZE
// Maximum pool size that each attribute set maintains
#define BOOST_LOG_ATTRIBUTE_SET_MAX_POOL_SIZE 8
#endif

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

//! A simple pooling allocator
template< typename T >
class pool_allocator :
    public std::allocator< T >
{
public:
    template< typename U >
    struct rebind
    {
        using other = pool_allocator< U >;
    };

    using base_type = std::allocator< T >;

#if BOOST_LOG_ATTRIBUTE_SET_MAX_POOL_SIZE > 0

    using value_type = typename std::allocator_traits< base_type >::value_type;
    using size_type = typename std::allocator_traits< base_type >::size_type;
    using difference_type = typename std::allocator_traits< base_type >::difference_type;
    using pointer = typename std::allocator_traits< base_type >::pointer;
    using const_pointer = typename std::allocator_traits< base_type >::const_pointer;
    using reference = value_type&;
    using const_reference = value_type const&;

private:
    pointer m_pool[BOOST_LOG_ATTRIBUTE_SET_MAX_POOL_SIZE];
    size_type m_pooled_count;

public:
    pool_allocator() : m_pooled_count(0)
    {
    }

    pool_allocator(pool_allocator const& that) :
        base_type(static_cast< base_type const& >(that)),
        m_pooled_count(0)
    {
    }

    template< typename U >
    pool_allocator(pool_allocator< U > const& that) :
        base_type(static_cast< typename pool_allocator< U >::base_type const& >(that)),
        m_pooled_count(0)
    {
    }

    ~pool_allocator()
    {
        for (size_type i = 0; i < m_pooled_count; ++i)
        {
            std::allocator_traits< base_type >::deallocate(*static_cast< base_type* >(this), m_pool[i], 1);
        }
    }

    pool_allocator& operator= (pool_allocator const& that)
    {
        base_type::operator= (static_cast< base_type const& >(that));
        return *this;
    }

    template< typename U >
    pool_allocator& operator= (pool_allocator< U > const& that)
    {
        base_type::operator= (
            static_cast< typename pool_allocator< U >::base_type const& >(that));
        return *this;
    }

    pointer allocate(size_type n, const void* hint = nullptr)
    {
        if (BOOST_LIKELY(m_pooled_count > 0))
        {
            --m_pooled_count;
            return m_pool[m_pooled_count];
        }
        else
        {
            return std::allocator_traits< base_type >::allocate(*static_cast< base_type* >(this), n, hint);
        }
    }

    void deallocate(pointer p, size_type n)
    {
        if (BOOST_LIKELY(m_pooled_count < (sizeof(m_pool) / sizeof(*m_pool))))
        {
            m_pool[m_pooled_count] = p;
            ++m_pooled_count;
        }
        else
        {
            std::allocator_traits< base_type >::deallocate(*static_cast< base_type* >(this), p, n);
        }
    }

#else

    template< typename U >
    pool_allocator(pool_allocator< U > const& that) :
        base_type(static_cast< typename pool_allocator< U >::base_type const& >(that))
    {
    }

#endif // BOOST_LOG_ATTRIBUTE_SET_MAX_POOL_SIZE > 0
};

//! Attribute set implementation
struct attribute_set::implementation
{
public:
    //! Attribute name identifier type
    using id_type = key_type::id_type;

    //! Allocator type
    using node_allocator = pool_allocator< node >;

    //! Node base class traits for the intrusive list
    struct node_traits
    {
        using node = node_base;
        using node_ptr = node*;
        using const_node_ptr = node const*;
        static node* get_next(const node* n) { return n->m_next; }
        static void set_next(node* n, node* next) { n->m_next = next; }
        static node* get_previous(const node* n) { return n->m_prev; }
        static void set_previous(node* n, node* prev) { n->m_prev = prev; }
    };

    //! Contained node traits for the intrusive list
    using value_traits = intrusive::derivation_value_traits<
        node,
        node_traits,
        intrusive::normal_link
    >;

    //! The container that allows to iterate through elements
    using node_list = intrusive::list<
        node,
        intrusive::value_traits< value_traits >,
        intrusive::constant_time_size< true >
    >;

    //! A hash table bucket
    struct bucket
    {
        //! Points to the first element in the bucket
        node* first;
        //! Points to the last element in the bucket (not the one after the last!)
        node* last;

        bucket() : first(nullptr), last(nullptr) {}
    };

    //! Cleanup function object used to erase elements from the container
    struct disposer
    {
        using result_type = void;

        explicit disposer(node_allocator& alloc) : m_allocator(alloc)
        {
        }
        void operator() (node* p) const
        {
            p->~node();
            m_allocator.deallocate(p, 1);
        }

    private:
        node_allocator& m_allocator;
    };

private:
    //! List of nodes
    node_list m_nodes;
    //! Node allocator
    node_allocator m_allocator;
    //! Number of buckets in the hash table
    static constexpr std::size_t bucket_count = static_cast< std::size_t >(1u) << BOOST_LOG_HASH_TABLE_SIZE_LOG;
    //! Hash table buckets
    bucket m_buckets[bucket_count];

public:
    implementation() = default;

    implementation(implementation const& that) : m_allocator(that.m_allocator)
    {
        node_list::const_iterator it = that.m_nodes.begin(), end = that.m_nodes.end();
        for (; it != end; ++it)
        {
            node* const n = m_allocator.allocate(1, nullptr);
            new (n) node(it->m_value.first, it->m_value.second);
            m_nodes.push_back(*n);

            bucket& b = get_bucket(it->m_value.first.id());
            if (b.first == nullptr)
                b.first = b.last = n;
            else
                b.last = n;
        }
    }

    implementation& operator= (implementation const&) = delete;

    ~implementation()
    {
        m_nodes.clear_and_dispose(disposer(m_allocator));
    }

    size_type size() const { return m_nodes.size(); }
    iterator begin() { return iterator(m_nodes.begin().pointed_node()); }
    iterator end() { return iterator(m_nodes.end().pointed_node()); }

    void clear()
    {
        m_nodes.clear_and_dispose(disposer(m_allocator));
        std::fill_n(m_buckets, bucket_count, bucket());
    }

    std::pair< iterator, bool > insert(key_type key, mapped_type const& data)
    {
        BOOST_ASSERT(!!key);

        bucket& b = get_bucket(key.id());
        node* p = b.first;
        if (p)
        {
            // The bucket is not empty, search among the elements
            p = find_in_bucket(key, b);
            if (p->m_value.first == key)
                return std::make_pair(iterator(p), false);
        }

        node* const n = m_allocator.allocate(1, nullptr);
        new (n) node(key, data);

        node_list::iterator it;
        if (b.first == nullptr)
        {
            // The bucket is empty
            b.first = b.last = n;
            it = m_nodes.end();
        }
        else if (p == b.last && key.id() > p->m_value.first.id())
        {
            // The new element should become the last element of the bucket
            it = m_nodes.iterator_to(*p);
            ++it;
            b.last = n;
        }
        else if (p == b.first)
        {
            // The new element should become the first element of the bucket
            it = m_nodes.iterator_to(*p);
            b.first = n;
        }
        else
        {
            // The new element should be within the bucket
            it = m_nodes.iterator_to(*p);
        }

        m_nodes.insert(it, *n);

        return std::make_pair(iterator(n), true);
    }

    void erase(iterator it)
    {
        using node_traits = node_list::node_traits;
        using value_traits = node_list::value_traits;

        node* p = static_cast< node* >(it.base());

        // Adjust bucket boundaries, if needed
        bucket& b = get_bucket(it->first.id());
        if (p == b.first)
        {
            if (p == b.last)
            {
                // The erased element is the only one in the bucket
                b.first = b.last = nullptr;
            }
            else
            {
                // The erased element is the first one in the bucket
                b.first = value_traits::to_value_ptr(node_traits::get_next(b.first));
            }
        }
        else if (p == b.last)
        {
            // The erased element is the last one in the bucket
            b.last = value_traits::to_value_ptr(node_traits::get_previous(b.last));
        }

        m_nodes.erase_and_dispose(m_nodes.iterator_to(*p), disposer(m_allocator));
    }

    iterator find(key_type key)
    {
        bucket& b = get_bucket(key.id());
        node* p = b.first;
        if (p)
        {
            // The bucket is not empty, search among the elements
            p = find_in_bucket(key, b);
            if (p->m_value.first == key)
                return iterator(p);
        }

        return end();
    }

private:
    //! The function returns a bucket for the specified element
    bucket& get_bucket(id_type id)
    {
        return m_buckets[id & (bucket_count - 1u)];
    }

    //! Attempts to find an element with the specified key in the bucket
    node* find_in_bucket(key_type key, bucket const& b)
    {
        using node_traits = node_list::node_traits;
        using value_traits = node_list::value_traits;

        // All elements within the bucket are sorted to speedup the search.
        node* p = b.first;
        while (p != b.last && p->m_value.first.id() < key.id())
        {
            p = value_traits::to_value_ptr(node_traits::get_next(p));
        }

        return p;
    }
};

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>

#endif // BOOST_LOG_ATTRIBUTE_SET_IMPL_HPP_INCLUDED_
