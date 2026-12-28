/*
 *          Copyright Andrey Semashev 2007 - 2015.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   formatter.hpp
 * \author Andrey Semashev
 * \date   13.07.2012
 *
 * The header contains a formatter function object definition.
 */

#ifndef BOOST_LOG_EXPRESSIONS_FORMATTER_HPP_INCLUDED_
#define BOOST_LOG_EXPRESSIONS_FORMATTER_HPP_INCLUDED_

#include <locale>
#include <ostream>
#include <utility>
#include <boost/core/ref.hpp>
#include <boost/log/detail/config.hpp>
#include <boost/log/detail/light_function.hpp>
#include <boost/log/attributes/attribute_value_set.hpp>
#include <boost/log/attributes/value_visitation.hpp>
#include <boost/log/core/record_view.hpp>
#include <boost/log/utility/formatting_ostream.hpp>
#include <boost/log/utility/functional/bind_output.hpp>
#include <boost/log/expressions/message.hpp>
#include <boost/log/detail/header.hpp>

#ifdef BOOST_HAS_PRAGMA_ONCE
#pragma once
#endif

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace expressions {

namespace aux {

// This reference class is a workaround for a Boost.Phoenix bug: https://svn.boost.org/trac/boost/ticket/9363
// It is needed to pass output streams by non-const reference to function objects wrapped in phoenix::bind and phoenix::function.
// It's an implementation detail and will be removed when Boost.Phoenix is fixed.
template< typename StreamT >
class stream_ref :
    public reference_wrapper< StreamT >
{
public:
    using char_type = typename StreamT::char_type;
    using traits_type = typename StreamT::traits_type;
    using allocator_type = typename StreamT::allocator_type;
    using streambuf_type = typename StreamT::streambuf_type;
    using string_type = typename StreamT::string_type;
    using ostream_type = typename StreamT::ostream_type;
    using pos_type = typename StreamT::pos_type;
    using off_type = typename StreamT::off_type;
    using int_type = typename StreamT::int_type;

    using failure = typename StreamT::failure;
    using fmtflags = typename StreamT::fmtflags;
    using iostate = typename StreamT::iostate;
    using openmode = typename StreamT::openmode;
    using seekdir = typename StreamT::seekdir;
    using Init = typename StreamT::Init;

    using event = typename StreamT::event;
    using event_callback = typename StreamT::event_callback;

    using sentry = typename StreamT::sentry;

    static constexpr fmtflags boolalpha = StreamT::boolalpha;
    static constexpr fmtflags dec = StreamT::dec;
    static constexpr fmtflags fixed = StreamT::fixed;
    static constexpr fmtflags hex = StreamT::hex;
    static constexpr fmtflags internal = StreamT::internal;
    static constexpr fmtflags left = StreamT::left;
    static constexpr fmtflags oct = StreamT::oct;
    static constexpr fmtflags right = StreamT::right;
    static constexpr fmtflags scientific = StreamT::scientific;
    static constexpr fmtflags showbase = StreamT::showbase;
    static constexpr fmtflags showpoint = StreamT::showpoint;
    static constexpr fmtflags skipws = StreamT::skipws;
    static constexpr fmtflags unitbuf = StreamT::unitbuf;
    static constexpr fmtflags uppercase = StreamT::uppercase;
    static constexpr fmtflags adjustfield = StreamT::adjustfield;
    static constexpr fmtflags basefield = StreamT::basefield;
    static constexpr fmtflags floatfield = StreamT::floatfield;

    static constexpr iostate badbit = StreamT::badbit;
    static constexpr iostate eofbit = StreamT::eofbit;
    static constexpr iostate failbit = StreamT::failbit;
    static constexpr iostate goodbit = StreamT::goodbit;

    static constexpr openmode app = StreamT::app;
    static constexpr openmode ate = StreamT::ate;
    static constexpr openmode binary = StreamT::binary;
    static constexpr openmode in = StreamT::in;
    static constexpr openmode out = StreamT::out;
    static constexpr openmode trunc = StreamT::trunc;

    static constexpr seekdir beg = StreamT::beg;
    static constexpr seekdir cur = StreamT::cur;
    static constexpr seekdir end = StreamT::end;

    static constexpr event erase_event = StreamT::erase_event;
    static constexpr event imbue_event = StreamT::imbue_event;
    static constexpr event copyfmt_event = StreamT::copyfmt_event;

public:
    BOOST_FORCEINLINE explicit stream_ref(StreamT& strm) : reference_wrapper< StreamT >(strm)
    {
    }

    template< typename T >
    BOOST_FORCEINLINE StreamT& operator<< (T&& val) const
    {
        StreamT& strm = this->get();
        strm << static_cast< T&& >(val);
        return strm;
    }
#if defined(BOOST_MSVC) && BOOST_MSVC < 1800
    // MSVC 10 and 11 generate broken code for the perfect forwarding version above if T is an array type (e.g. a string literal)
    template< typename T, unsigned int N >
    BOOST_FORCEINLINE StreamT& operator<< (T (&val)[N]) const
    {
        StreamT& strm = this->get();
        strm << val;
        return strm;
    }
#endif

    BOOST_FORCEINLINE void attach(string_type& str) const { this->get().attach(str); }
    BOOST_FORCEINLINE void detach() const { this->get().detach(); }
    BOOST_FORCEINLINE string_type const& str() const { return this->get().str(); }
    BOOST_FORCEINLINE ostream_type& stream() const { return this->get().stream(); }
    BOOST_FORCEINLINE fmtflags flags() const { return this->get().flags(); }
    BOOST_FORCEINLINE fmtflags flags(fmtflags f) const { return this->get().flags(f); }
    BOOST_FORCEINLINE fmtflags setf(fmtflags f) const { return this->get().setf(f); }
    BOOST_FORCEINLINE fmtflags setf(fmtflags f, fmtflags mask) const { return this->get().setf(f, mask); }
    BOOST_FORCEINLINE void unsetf(fmtflags f) const { this->get().unsetf(f); }

    BOOST_FORCEINLINE std::streamsize precision() const { return this->get().precision(); }
    BOOST_FORCEINLINE std::streamsize precision(std::streamsize p) const { return this->get().precision(p); }

    BOOST_FORCEINLINE std::streamsize width() const { return this->get().width(); }
    BOOST_FORCEINLINE std::streamsize width(std::streamsize w) const { return this->get().width(w); }

    BOOST_FORCEINLINE std::locale getloc() const { return this->get().getloc(); }
    BOOST_FORCEINLINE std::locale imbue(std::locale const& loc) const { return this->get().imbue(loc); }

    static BOOST_FORCEINLINE int xalloc() { return StreamT::xalloc(); }
    BOOST_FORCEINLINE long& iword(int index) const { return this->get().iword(index); }
    BOOST_FORCEINLINE void*& pword(int index) const { return this->get().pword(index); }

    BOOST_FORCEINLINE void register_callback(event_callback fn, int index) const { this->get().register_callback(fn, index); }

    static BOOST_FORCEINLINE bool sync_with_stdio(bool sync = true) { return StreamT::sync_with_stdio(sync); }

    BOOST_FORCEINLINE explicit operator bool () const { return !this->operator! (); }
    BOOST_FORCEINLINE bool operator! () const { return !this->get(); }

    BOOST_FORCEINLINE iostate rdstate() const { return this->get().rdstate(); }
    BOOST_FORCEINLINE void clear(iostate state = goodbit) const { this->get().clear(state); }
    BOOST_FORCEINLINE void setstate(iostate state) const { this->get().setstate(state); }
    BOOST_FORCEINLINE bool good() const { return this->get().good(); }
    BOOST_FORCEINLINE bool eof() const { return this->get().eof(); }
    BOOST_FORCEINLINE bool fail() const { return this->get().fail(); }
    BOOST_FORCEINLINE bool bad() const { return this->get().bad(); }

    BOOST_FORCEINLINE iostate exceptions() const { return this->get().exceptions(); }
    BOOST_FORCEINLINE void exceptions(iostate s) const { this->get().exceptions(s); }

    BOOST_FORCEINLINE ostream_type* tie() const { return this->get().tie(); }
    BOOST_FORCEINLINE ostream_type* tie(ostream_type* strm) const { return this->get().tie(strm); }

    BOOST_FORCEINLINE streambuf_type* rdbuf() const { return this->get().rdbuf(); }

    BOOST_FORCEINLINE StreamT& copyfmt(std::basic_ios< char_type, traits_type >& rhs) const { return this->get().copyfmt(rhs); }
    BOOST_FORCEINLINE StreamT& copyfmt(StreamT& rhs) const { return this->get().copyfmt(rhs); }

    BOOST_FORCEINLINE char_type fill() const { return this->get().fill(); }
    BOOST_FORCEINLINE char_type fill(char_type ch) const { return this->get().fill(ch); }

    BOOST_FORCEINLINE char narrow(char_type ch, char def) const { return this->get().narrow(ch, def); }
    BOOST_FORCEINLINE char_type widen(char ch) const { return this->get().widen(ch); }

    BOOST_FORCEINLINE StreamT& flush() const { return this->get().flush(); }

    BOOST_FORCEINLINE pos_type tellp() const { return this->get().tellp(); }
    BOOST_FORCEINLINE StreamT& seekp(pos_type pos) const { return this->get().seekp(pos); }
    BOOST_FORCEINLINE StreamT& seekp(off_type off, std::ios_base::seekdir dir) const { return this->get().seekp(off, dir); }

    template< typename CharT >
    BOOST_FORCEINLINE typename boost::log::aux::enable_if_streamable_char_type< CharT, StreamT& >::type
    put(CharT c) const { return this->get().put(c); }

    template< typename CharT >
    BOOST_FORCEINLINE typename boost::log::aux::enable_if_streamable_char_type< CharT, StreamT& >::type
    write(const CharT* p, std::streamsize size) const { return this->get().write(p, size); }
};

#if defined(BOOST_NO_CXX17_INLINE_VARIABLES)
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::boolalpha;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::dec;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::fixed;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::hex;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::internal;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::left;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::oct;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::right;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::scientific;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::showbase;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::showpoint;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::skipws;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::unitbuf;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::uppercase;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::adjustfield;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::basefield;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::fmtflags stream_ref< StreamT >::floatfield;

template< typename StreamT >
constexpr typename stream_ref< StreamT >::iostate stream_ref< StreamT >::badbit;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::iostate stream_ref< StreamT >::eofbit;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::iostate stream_ref< StreamT >::failbit;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::iostate stream_ref< StreamT >::goodbit;

template< typename StreamT >
constexpr typename stream_ref< StreamT >::openmode stream_ref< StreamT >::app;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::openmode stream_ref< StreamT >::ate;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::openmode stream_ref< StreamT >::binary;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::openmode stream_ref< StreamT >::in;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::openmode stream_ref< StreamT >::out;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::openmode stream_ref< StreamT >::trunc;

template< typename StreamT >
constexpr typename stream_ref< StreamT >::seekdir stream_ref< StreamT >::beg;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::seekdir stream_ref< StreamT >::cur;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::seekdir stream_ref< StreamT >::end;

template< typename StreamT >
constexpr typename stream_ref< StreamT >::event stream_ref< StreamT >::erase_event;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::event stream_ref< StreamT >::imbue_event;
template< typename StreamT >
constexpr typename stream_ref< StreamT >::event stream_ref< StreamT >::copyfmt_event;
#endif // BOOST_NO_CXX17_INLINE_VARIABLES

//! Default log record message formatter
struct message_formatter
{
    using result_type = void;

    message_formatter() : m_message_name(expressions::tag::message::get_name())
    {
    }

    template< typename StreamT >
    BOOST_FORCEINLINE result_type operator() (record_view const& rec, StreamT& strm) const
    {
        boost::log::visit< expressions::tag::message::value_type >(m_message_name, rec, boost::log::bind_output(strm));
    }

private:
    const attribute_name m_message_name;
};

} // namespace aux

} // namespace expressions

/*!
 * Log record formatter function wrapper.
 */
template< typename CharT >
class basic_formatter
{
private:
    using this_type = basic_formatter;

public:
    //! Result type
    using result_type = void;

    //! Character type
    using char_type = CharT;
    //! Output stream type
    using stream_type = basic_formatting_ostream< char_type >;

private:
    //! Filter function type
    using formatter_type = boost::log::aux::light_function< void (record_view const&, expressions::aux::stream_ref< stream_type >) >;

private:
    //! Formatter function
    formatter_type m_formatter;

public:
    /*!
     * Default constructor. Creates a formatter that only outputs log message.
     */
    basic_formatter() : m_formatter(expressions::aux::message_formatter())
    {
    }
    /*!
     * Copy constructor
     */
    basic_formatter(basic_formatter const& that) : m_formatter(that.m_formatter)
    {
    }
    /*!
     * Move constructor. The moved-from formatter is left in an unspecified state.
     */
    basic_formatter(this_type&& that) noexcept : m_formatter(std::move(that.m_formatter))
    {
    }

    /*!
     * Initializing constructor. Creates a formatter which will invoke the specified function object.
     */
    template< typename FunT >
    basic_formatter(FunT&& fun) : m_formatter(std::forward< FunT >(fun))
    {
    }

    /*!
     * Move assignment. The moved-from formatter is left in an unspecified state.
     */
    basic_formatter& operator= (this_type&& that) noexcept
    {
        m_formatter.swap(that.m_formatter);
        return *this;
    }
    /*!
     * Copy assignment.
     */
    basic_formatter& operator= (this_type const& that)
    {
        m_formatter = that.m_formatter;
        return *this;
    }
    /*!
     * Initializing assignment. Sets the specified function object to the formatter.
     */
    template< typename FunT >
    basic_formatter& operator= (FunT&& fun)
    {
        this_type(std::forward< FunT >(fun)).swap(*this);
        return *this;
    }

    /*!
     * Formatting operator.
     *
     * \param rec A log record to format.
     * \param strm A stream to put the formatted characters to.
     */
    result_type operator() (record_view const& rec, stream_type& strm) const
    {
        m_formatter(rec, expressions::aux::stream_ref< stream_type >(strm));
    }

    /*!
     * Resets the formatter to the default. The default formatter only outputs message text.
     */
    void reset()
    {
        m_formatter = expressions::aux::message_formatter();
    }

    /*!
     * Swaps two formatters
     */
    void swap(basic_formatter& that) noexcept
    {
        m_formatter.swap(that.m_formatter);
    }
};

template< typename CharT >
inline void swap(basic_formatter< CharT >& left, basic_formatter< CharT >& right) noexcept
{
    left.swap(right);
}

#ifdef BOOST_LOG_USE_CHAR
using formatter = basic_formatter< char >;
#endif
#ifdef BOOST_LOG_USE_WCHAR_T
using wformatter = basic_formatter< wchar_t >;
#endif

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>

#endif // BOOST_LOG_EXPRESSIONS_FORMATTER_HPP_INCLUDED_
