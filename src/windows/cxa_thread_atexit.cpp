/*
 *             Copyright Andrey Semashev 2026.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   cxa_thread_atexit.cpp
 * \author Andrey Semashev
 * \date   28.12.2026
 *
 * \brief  This file is the Boost.Log library implementation, see the library documentation
 *         at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 *
 * This file contains a workaround for a MinGW-w64 bug on 32-bit x86 target. When a `thread_local`
 * object has a non-trivial destructor, gcc passes a pointer to it to `__cxa_thread_atexit` to schedule
 * destruction of the object when the thread terminates. The problem is that on 32-bit x86 the destructor
 * uses `__thiscall` calling convention and `__cxa_thread_atexit` expects the default `__cdecl`. Because
 * of this mismatch, when the destructor is called, there is garbage in ecx instead of `this`, and
 * the program crashes.
 *
 * This does not affect x86-64 as there is no calling convention mismatch. The bug was fixed in
 * MinGW-w64 C runtime 9 and later in upstream gcc 11. This does not affect clang.
 *
 * https://sourceforge.net/p/mingw-w64/bugs/527/
 * https://gcc.gnu.org/bugzilla/show_bug.cgi?id=83562
 *
 * Another relevant problem is that on some MinGW-w64 gcc versions, TLS storage can be freed before
 * libsupc++ runs `thread_local` destructors, which results in a use-after-free and a crash or not
 * calling the destructors at all:
 *
 * https://github.com/msys2/MINGW-packages/issues/2519
 * https://github.com/msys2/MINGW-packages/issues/7096
 *
 * The workaround is to override `__cxa_thread_atexit` and hook into pthread TLS destructors.
 */

#include <cstddef> // Defines __MINGW64_VERSION_MAJOR

#if defined(__MINGW32__) && !defined(__MINGW64__) && defined(__MINGW64_VERSION_MAJOR) && \
    defined(__GNUC__) && !defined(__clang__) && \
    ((__GNUC__ < 11) || (__MINGW64_VERSION_MAJOR < 9))

#include <cstdlib>
#include <pthread.h>
#include <windows.h>
#include <boost/config.hpp>

extern "C"
int __cxa_thread_atexit(void (*dtor)(void*), void* obj, void* /*dso_symbol*/);

namespace {

//! Single-linked list of TLS destructors
class thread_atexit_list
{
public:
    using destructor_t = void (__thiscall*)(void*);

private:
    struct slist_entry
    {
        destructor_t dtor;
        void* object;
        slist_entry* next;
    };

private:
    //! TLS for pointer to the head of the slist of destructors
    pthread_key_t m_tls;
    //! Indicates whether TLS key is initialized
    bool m_initialized;

public:
    thread_atexit_list() noexcept : m_tls(), m_initialized(false)
    {
        if (BOOST_LIKELY(pthread_key_create(&m_tls, &thread_atexit_list::invoke_destructors) == 0))
            m_initialized = true;

        // Prevent the module from being unloaded while there are registered destructors
        HMODULE module = nullptr;
        GetModuleHandleExW
        (
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast< LPCWSTR >(&__cxa_thread_atexit),
            &module
        );
    }

    //! Adds a new destructor to be called at thread exit
    int add(destructor_t dtor, void* obj) noexcept
    {
        if (BOOST_UNLIKELY(!m_initialized))
            return -1;

        slist_entry* entry = static_cast< slist_entry* >(std::malloc(sizeof(slist_entry)));
        if (BOOST_UNLIKELY(!entry))
            return -1;

        entry->dtor = dtor;
        entry->object = obj;
        entry->next = static_cast< slist_entry* >(pthread_getspecific(m_tls));
        if (BOOST_UNLIKELY(pthread_setspecific(m_tls, entry) != 0))
        {
            std::free(entry);
            return -1;
        }

        return 0;
    }

private:
    //! Invokes TLS destructors
    static void invoke_destructors(void* p)
    {
        slist_entry* entry = static_cast< slist_entry* >(p);
        while (entry != nullptr)
        {
            (entry->dtor)(entry->object);
            slist_entry* next = entry->next;
            std::free(entry);
            entry = next;
        }
    }
};

} // namespace

extern "C"
int __cxa_thread_atexit(void (*dtor)(void*), void* obj, void* /*dso_symbol*/)
{
    static thread_atexit_list dtor_list;
    return dtor_list.add(reinterpret_cast< thread_atexit_list::destructor_t >(dtor), obj);
}

#endif // defined(__MINGW32__) ...
