/*
 *             Copyright Andrey Semashev 2026.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   sink_syslog_backend.cpp
 * \author Andrey Semashev
 * \date   30.12.2026
 *
 * \brief  This file contains tests for the \c syslog_backend class.
 */

#if defined(BOOST_LOG_USE_NATIVE_SYSLOG) && defined(__linux__)
// Testing native syslog implementation requires intercepting syslog API, which is only possible
// with Linux-like symbol linking. Also, different OSes may have slightly different syslog API,
// which may make the ABI different between our replacement functions and the real ones.
#define BOOST_LOG_TEST_NATIVE_SYSLOG
#endif

#if !defined(BOOST_LOG_WITHOUT_SYSLOG) && (!defined(BOOST_LOG_WITHOUT_ASIO) || defined(BOOST_LOG_TEST_NATIVE_SYSLOG))

#define BOOST_TEST_MODULE sink_syslog_backend

#include <boost/log/sinks/syslog_backend.hpp>
#include <boost/log/sinks/syslog_constants.hpp>
#include <boost/log/attributes/attribute_set.hpp>
#include <boost/log/attributes/constant.hpp>
#include <boost/log/exceptions.hpp>
#if !defined(BOOST_LOG_WITHOUT_ASIO)
#include <boost/asio/ip/udp.hpp>
#include <boost/asio/ip/host_name.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/buffer.hpp>
#include <boost/system/error_code.hpp>
#endif // !defined(BOOST_LOG_WITHOUT_ASIO)
#include <boost/test/unit_test.hpp>
#include <cstddef>
#include <cstdarg>
#include <cstring>
#include <ctime>
#include <chrono>
#include <memory>
#include <vector>
#include <string>
#include <exception>

#include "char_definitions.hpp"
#include "make_record.hpp"

namespace logging = boost::log;
namespace sinks = logging::sinks;
namespace keywords = logging::keywords;
namespace attrs = logging::attributes;
#if !defined(BOOST_LOG_WITHOUT_ASIO)
namespace asio = boost::asio;
#endif // !defined(BOOST_LOG_WITHOUT_ASIO)

using record_view = logging::record_view;
//! The \c syslog_backend operates on \c char only, so the \c char test data is used directly.
using data = test_data< char >;
using syslog_level = sinks::syslog::level;
using syslog_facility = sinks::syslog::facility;

#if defined(BOOST_LOG_TEST_NATIVE_SYSLOG)

////////////////////////////////////////////////////////////////////////////
//  Native syslog interception
//
//  The native \c syslog_backend implementation routes log records through the
//  POSIX \c openlog / \c syslog / \c closelog functions. To test that implementation
//  without depending on a running syslog daemon or any special system configuration,
//  this translation unit defines its own \c extern "C" versions of those functions.
//  Because the test object file is linked before the Boost.Log static library (and
//  before the C library), the library's calls bind to these definitions instead of
//  the ones provided by the system. The definitions simply record the arguments so
//  that the tests can inspect them.
////////////////////////////////////////////////////////////////////////////

namespace {

//! A single recorded \c openlog call
struct openlog_record
{
    std::string ident;             //!< The ident string; empty if a null pointer was passed
    bool ident_was_null;           //!< \c true if \c openlog was called with a null ident
    int option;                    //!< The \c logopt argument
    int facility;                  //!< The \c facility argument
};

//! A single recorded \c syslog call
struct syslog_record
{
    int pri;                       //!< The priority argument (facility | level)
    std::string message;           //!< The message (the sole argument when the format is "%s")
    bool plain_string_format;      //!< \c true if the format string was exactly "%s"
};

//! The collection of recorded native syslog calls
struct native_syslog_recorder
{
    std::vector< openlog_record > openlog_calls;
    std::vector< syslog_record > syslog_calls;
    unsigned int closelog_calls;

    native_syslog_recorder() : closelog_calls(0u) {}

    void reset()
    {
        openlog_calls.clear();
        syslog_calls.clear();
        closelog_calls = 0u;
    }
};

//! The global recorder instance
native_syslog_recorder g_native_syslog_recorder;

/*!
 * Records a syslog call with the given priority and format string. The native backend always
 * calls syslog with a plain "%s" format and a single string argument; that argument is extracted
 * and recorded when the format matches. Otherwise the format string itself is recorded so that
 * the tests can still report something meaningful.
 */
void record_syslog_call_v(int pri, const char* fmt, va_list ap)
{
    syslog_record record;
    record.pri = pri;
    record.plain_string_format = false;
    if (fmt != nullptr && std::strcmp(fmt, "%s") == 0)
    {
        const char* arg = va_arg(ap, const char*);
        record.message = (arg != nullptr) ? std::string(arg) : std::string();
        record.plain_string_format = true;
    }
    else
    {
        record.message = (fmt != nullptr) ? std::string(fmt) : std::string();
    }
    g_native_syslog_recorder.syslog_calls.push_back(record);
}

} // namespace

extern "C" void openlog(const char* ident, int option, int facility)
{
    openlog_record record;
    record.ident_was_null = (ident == nullptr);
    record.ident = (ident != nullptr) ? std::string(ident) : std::string();
    record.option = option;
    record.facility = facility;
    g_native_syslog_recorder.openlog_calls.push_back(record);
}

extern "C" void syslog(int pri, const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    record_syslog_call_v(pri, fmt, ap);
    va_end(ap);
}

/*!
 * The fortified variant of \c syslog. When the library is compiled with \c _FORTIFY_SOURCE,
 * glibc's \c <syslog.h> redirects calls to \c syslog to \c __syslog_chk (see glibc's
 * \c bits/syslog.h). This definition intercepts those redirected calls as well, so that the
 * native backend's log records can be inspected regardless of whether the library was built
 * with or without fortification. The extra \a flag argument (the fortification level) is not
 * used by the tests.
 */
extern "C" void __syslog_chk(int pri, int flag, const char* fmt, ...)
{
    static_cast< void >(flag);
    va_list ap;
    va_start(ap, fmt);
    record_syslog_call_v(pri, fmt, ap);
    va_end(ap);
}

extern "C" void closelog()
{
    ++g_native_syslog_recorder.closelog_calls;
}

#endif // defined(BOOST_LOG_TEST_NATIVE_SYSLOG)

////////////////////////////////////////////////////////////////////////////
//  Severity level mapping tests
//
//  The \c direct_severity_mapping and \c custom_severity_mapping classes are tested
//  both with an integer and with an enumeration as the attribute value type.
////////////////////////////////////////////////////////////////////////////

namespace {

//! A custom enumeration used as the attribute value type in the severity mapping tests
enum severity_enum
{
    severity_low = 0,      //!< Maps onto the lowest syslog level when used directly
    severity_mid = 3,      //!< Not used by the custom mapping (to exercise the default value)
    severity_high = 6      //!< Maps onto the highest syslog level when used directly
};

} // namespace

// The test verifies that direct_severity_mapping returns the attribute value converted to the
// syslog level, and the default level when the attribute is missing or has an unexpected type.
BOOST_AUTO_TEST_CASE(direct_severity_mapping_integer)
{
    using mapper_type = sinks::syslog::direct_severity_mapping< int >;
    mapper_type mapper(data::attr1());

    // The default level (info) is returned when the attribute is not present.
    {
        record_view rec = make_record_view();
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::info));
    }

    // The integer attribute value is used as the syslog level directly.
    for (int lev = 0; lev < 8; ++lev)
    {
        attrs::constant< int > attr(lev);
        logging::attribute_set set;
        set[data::attr1()] = attr;
        record_view rec = make_record_view(set);
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), lev);
    }

    // An attribute of an unexpected type is not extracted, so the default level is returned.
    {
        attrs::constant< double > attr(3.0);
        logging::attribute_set set;
        set[data::attr1()] = attr;
        record_view rec = make_record_view(set);
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::info));
    }
}

// The test verifies that direct_severity_mapping works when the attribute value type is an
// enumeration. The underlying value of the enumeration is used as the syslog level.
BOOST_AUTO_TEST_CASE(direct_severity_mapping_enum)
{
    using mapper_type = sinks::syslog::direct_severity_mapping< severity_enum >;
    mapper_type mapper(data::attr1());

    // The default level (info) is returned when the attribute is not present.
    {
        record_view rec = make_record_view();
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::info));
    }

    // The enumeration value is converted to the syslog level using its underlying value.
    {
        attrs::constant< severity_enum > attr(severity_low); // 0 -> emergency
        logging::attribute_set set;
        set[data::attr1()] = attr;
        record_view rec = make_record_view(set);
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::emergency));
    }
    {
        attrs::constant< severity_enum > attr(severity_high); // 6 -> info
        logging::attribute_set set;
        set[data::attr1()] = attr;
        record_view rec = make_record_view(set);
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::info));
    }

    // An attribute of an unexpected type is not extracted, so the default level is returned.
    {
        attrs::constant< int > attr(severity_mid);
        logging::attribute_set set;
        set[data::attr1()] = attr;
        record_view rec = make_record_view(set);
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::info));
    }
}

// The test verifies that custom_severity_mapping returns the mapped level for known attribute
// values, and the default level otherwise.
BOOST_AUTO_TEST_CASE(custom_severity_mapping_integer)
{
    using mapper_type = sinks::syslog::custom_severity_mapping< int >;
    mapper_type mapper(data::attr1());
    mapper[10] = syslog_level::emergency;
    mapper[20] = syslog_level::debug;

    // The default level (info) is returned when the attribute is not present.
    {
        record_view rec = make_record_view();
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::info));
    }

    // The mapped values are returned.
    {
        attrs::constant< int > attr(10);
        logging::attribute_set set;
        set[data::attr1()] = attr;
        record_view rec = make_record_view(set);
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::emergency));
    }
    {
        attrs::constant< int > attr(20);
        logging::attribute_set set;
        set[data::attr1()] = attr;
        record_view rec = make_record_view(set);
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::debug));
    }

    // An unmapped value falls back to the default level.
    {
        attrs::constant< int > attr(15);
        logging::attribute_set set;
        set[data::attr1()] = attr;
        record_view rec = make_record_view(set);
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::info));
    }

    // An attribute of an unexpected type is not extracted, so the default level is returned.
    {
        attrs::constant< double > attr(10.0);
        logging::attribute_set set;
        set[data::attr1()] = attr;
        record_view rec = make_record_view(set);
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::info));
    }
}

// The test verifies that custom_severity_mapping works when the attribute value type is an
// enumeration.
BOOST_AUTO_TEST_CASE(custom_severity_mapping_enum)
{
    using mapper_type = sinks::syslog::custom_severity_mapping< severity_enum >;
    mapper_type mapper(data::attr1());
    mapper[severity_low] = syslog_level::emergency;
    mapper[severity_high] = syslog_level::debug;

    // The default level (info) is returned when the attribute is not present.
    {
        record_view rec = make_record_view();
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::info));
    }

    // The mapped enumeration values are returned.
    {
        attrs::constant< severity_enum > attr(severity_low);
        logging::attribute_set set;
        set[data::attr1()] = attr;
        record_view rec = make_record_view(set);
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::emergency));
    }
    {
        attrs::constant< severity_enum > attr(severity_high);
        logging::attribute_set set;
        set[data::attr1()] = attr;
        record_view rec = make_record_view(set);
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::debug));
    }

    // An unmapped enumeration value falls back to the default level.
    {
        attrs::constant< severity_enum > attr(severity_mid);
        logging::attribute_set set;
        set[data::attr1()] = attr;
        record_view rec = make_record_view(set);
        BOOST_CHECK_EQUAL(static_cast< int >(mapper(rec)), static_cast< int >(syslog_level::info));
    }
}

#if !defined(BOOST_LOG_WITHOUT_ASIO)

////////////////////////////////////////////////////////////////////////////
//  UDP socket-based backend tests
//
//  The udp_socket_based implementation sends RFC3164 syslog packets over UDP. The
//  tests below open a UDP socket bound to a loopback address on a random available
//  port, point the backend at it, and verify the format and contents of the received
//  packets. The parsing code is written to be resilient to malformed or truncated
//  packets: it reports an error instead of crashing.
////////////////////////////////////////////////////////////////////////////

namespace {

//! The parsed representation of an RFC3164 syslog packet
struct parsed_syslog_packet
{
    bool valid;          //!< \c true if the packet was parsed successfully
    int pri;             //!< The priority value (facility | level)
    std::string month;   //!< The three-letter month name
    int day;             //!< The day of the month (1-31)
    int hour;            //!< The hour (0-23)
    int minute;          //!< The minute (0-59)
    int second;          //!< The second (0-60)
    std::string hostname; //!< The host name field
    std::string message;  //!< The message field (the remainder of the packet)

    parsed_syslog_packet() :
        valid(false),
        pri(0),
        day(0),
        hour(0),
        minute(0),
        second(0)
    {}
};

//! \c true if \a c is an ASCII decimal digit
inline bool is_digit(char c)
{
    return c >= '0' && c <= '9';
}

/*!
 * Parses an RFC3164 syslog packet of the form:
 * \c "<PRI>Mon DD HH:MM:SS HOSTNAME MESSAGE".
 *
 * \returns `true` if the packet was successfully parsed into `out`, otherwise `false`.
 */
bool parse_syslog_packet(const char* data, std::size_t size, parsed_syslog_packet& out)
{
    out = parsed_syslog_packet();
    std::size_t pos = 0;

    // The packet must start with '<'.
    if (size == 0 || data[pos] != '<')
        return false;
    ++pos;

    // Parse the PRI: one or more digits terminated by '>'.
    std::size_t pri_start = pos;
    while (pos < size && is_digit(data[pos]))
        ++pos;
    if (pos == pri_start) // No digits
        return false;
    if (pos >= size || data[pos] != '>')
        return false;
    {
        long value = 0;
        for (std::size_t i = pri_start; i < pos; ++i)
        {
            value = value * 10 + (data[i] - '0');
            if (value > 9999) // Guard against overflow; PRI is a small value
                return false;
        }
        out.pri = static_cast< int >(value);
    }
    ++pos; // Skip '>'

    // The month is three characters immediately after '>'.
    if (pos + 3 > size)
        return false;
    out.month.assign(data + pos, 3);
    pos += 3;

    // A space separates the month from the day.
    if (pos >= size || data[pos] != ' ')
        return false;
    ++pos;

    // The day occupies a two-character field ("%2d"), possibly space-padded.
    if (pos + 2 > size)
        return false;
    {
        char day_field[3] = { data[pos], data[pos + 1], '\0' };
        const char* d = day_field;
        while (*d == ' ')
            ++d;
        if (*d == '\0') // The field is blank
            return false;
        int day = 0;
        for (; *d != '\0'; ++d)
        {
            if (!is_digit(*d))
                return false;
            day = day * 10 + (*d - '0');
        }
        if (day < 1 || day > 31)
            return false;
        out.day = day;
    }
    pos += 2;

    // A space separates the day from the timestamp.
    if (pos >= size || data[pos] != ' ')
        return false;
    ++pos;

    // The timestamp is eight characters in the "HH:MM:SS" form.
    if (pos + 8 > size)
        return false;
    {
        if (!is_digit(data[pos]) || !is_digit(data[pos + 1]) || data[pos + 2] != ':'
            || !is_digit(data[pos + 3]) || !is_digit(data[pos + 4]) || data[pos + 5] != ':'
            || !is_digit(data[pos + 6]) || !is_digit(data[pos + 7]))
            return false;
        out.hour = (data[pos] - '0') * 10 + (data[pos + 1] - '0');
        out.minute = (data[pos + 3] - '0') * 10 + (data[pos + 4] - '0');
        out.second = (data[pos + 6] - '0') * 10 + (data[pos + 7] - '0');
        if (out.hour > 23 || out.minute > 59 || out.second > 60)
            return false;
    }
    pos += 8;

    // A space separates the timestamp from the host name.
    if (pos >= size || data[pos] != ' ')
        return false;
    ++pos;

    // The host name extends up to the next space.
    {
        std::size_t host_start = pos;
        while (pos < size && data[pos] != ' ')
            ++pos;
        if (pos == host_start) // Empty host name
            return false;
        out.hostname.assign(data + host_start, pos - host_start);
    }

    // A space separates the host name from the message.
    if (pos >= size || data[pos] != ' ')
        return false;
    ++pos;

    // The message is the remainder of the packet (possibly empty).
    out.message.assign(data + pos, size - pos);
    out.valid = true;
    return true;
}

//! A UDP listener bound to a loopback address on a random port
class udp_listener
{
public:
    explicit udp_listener(bool ipv6)
    {
        try
        {
            asio::ip::udp::endpoint bind_endpoint =
                ipv6 ? asio::ip::udp::endpoint(asio::ip::address_v6::loopback(), 0u)
                     : asio::ip::udp::endpoint(asio::ip::address_v4::loopback(), 0u);
            m_socket.reset(new asio::ip::udp::socket(m_io_context, bind_endpoint));
            m_local_endpoint = m_socket->local_endpoint();
            m_available = true;
        }
        catch (std::exception const& e)
        {
            // The address family or the loopback address is not available on this system.
            m_available = false;
            m_error = e.what();
        }
    }

    //! \c true if the listener was set up successfully
    bool is_available() const { return m_available; }
    //! The error describing why the listener is unavailable (if it is)
    std::string const& error() const { return m_error; }
    //! The port the listener is bound to
    unsigned short port() const { return m_local_endpoint.port(); }
    //! The loopback address the listener is bound to
    asio::ip::address address() const { return m_local_endpoint.address(); }

    /*!
     * Receives a single datagram. The receive is bounded by a deadline so that the test
     * never hangs if the packet is lost. Returns \c true on success; otherwise \a error
     * is set to a diagnostic description.
     */
    bool receive(std::vector< char >& buffer, std::string& error)
    {
        buffer.assign(4096, 0);
        bool done = false;
        bool timed_out = false;
        std::size_t bytes_received = 0;
        asio::ip::udp::endpoint sender;

        m_socket->async_receive_from(
            asio::buffer(buffer.data(), buffer.size()), sender,
            [&](const boost::system::error_code& ec, std::size_t bytes_transferred)
            {
                if (!ec)
                {
                    done = true;
                    bytes_received = bytes_transferred;
                }
                else if (ec != asio::error::operation_aborted)
                {
                    error = ec.message();
                }
                m_io_context.stop();
            });

        asio::steady_timer timer(m_io_context);
        timer.expires_after(std::chrono::seconds(5));
        timer.async_wait(
            [&](const boost::system::error_code& ec)
            {
                if (!ec)
                {
                    timed_out = true;
                    m_socket->cancel();
                }
                m_io_context.stop();
            });

        m_io_context.run();

        if (timed_out)
        {
            error = "timed out waiting for a syslog packet";
            return false;
        }
        if (!done)
            return false; // The receive handler has set the error

        buffer.resize(bytes_received);
        return true;
    }

private:
    asio::io_context m_io_context;
    std::unique_ptr< asio::ip::udp::socket > m_socket;
    asio::ip::udp::endpoint m_local_endpoint;
    bool m_available;
    std::string m_error;
};

//! A severity mapper that always returns a fixed level
struct fixed_level_mapper
{
    syslog_level level;

    explicit fixed_level_mapper(syslog_level lev) : level(lev) {}

    syslog_level operator()(record_view const&) const { return level; }
};

//! The outcome of sending a single syslog record over UDP
struct udp_send_result
{
    bool network_available;   //!< \c false if the loopback address family is unavailable
    bool received;            //!< \c true if a packet was received
    std::string skip_reason;  //!< The diagnostic describing why the network is unavailable
    std::string receive_error; //!< The diagnostic describing why no packet was received
    std::vector< char > data;  //!< The received packet bytes
    std::time_t time_before;   //!< The time captured before the record was sent
    std::time_t time_after;    //!< The time captured after the record was sent

    udp_send_result() :
        network_available(false),
        received(false),
        time_before(0),
        time_after(0)
    {
    }
};

/*!
 * Sends a single log record through a udp_socket_based \c syslog_backend pointed at a
 * freshly created loopback listener, and receives the resulting packet.
 */
udp_send_result send_udp_syslog_record(
    bool ipv6,
    syslog_facility facility,
    sinks::syslog_backend::severity_mapper_type const& mapper,
    record_view const& rec,
    std::string const& message)
{
    udp_send_result result;

    udp_listener listener(ipv6);
    if (!listener.is_available())
    {
        result.skip_reason = listener.error();
        return result;
    }
    result.network_available = true;

    try
    {
        sinks::syslog_backend backend(
            keywords::use_impl = sinks::syslog::udp_socket_based,
            keywords::ip_version = ipv6 ? sinks::v6 : sinks::v4,
            keywords::facility = facility);
        if (!mapper.empty())
            backend.set_severity_mapper(mapper);
        backend.set_target_address(listener.address(), listener.port());

        result.time_before = std::time(nullptr);
        backend.consume(rec, message);
        result.time_after = std::time(nullptr);
    }
    catch (std::exception const& e)
    {
        result.receive_error = e.what();
        return result;
    }

    result.received = listener.receive(result.data, result.receive_error);
    return result;
}

} // namespace

namespace {

//! Validates that the packet timestamp corresponds to the current local time captured before
//! and after the record was sent.
void verify_packet_timestamp(parsed_syslog_packet const& pkt, std::time_t time_before, std::time_t time_after)
{
    static const char* const month_names[12] =
    {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };

    std::tm tm_before = *std::localtime(&time_before);
    std::tm tm_after = *std::localtime(&time_after);

    // The month and the day must match the current date, taking into account either the time
    // before or the time after the record was sent (to tolerate the record being sent across
    // the midnight boundary).
    BOOST_CHECK_MESSAGE(
        pkt.month == month_names[tm_before.tm_mon] || pkt.month == month_names[tm_after.tm_mon],
        "The packet month '" << pkt.month << "' does not match the current month");
    BOOST_CHECK_MESSAGE(
        pkt.day == tm_before.tm_mday || pkt.day == tm_after.tm_mday,
        "The packet day " << pkt.day << " does not match the current day");

    // The time of day must fall within the [before, after] window (with a small tolerance),
    // unless the window crosses the midnight boundary.
    int sec_before = tm_before.tm_hour * 3600 + tm_before.tm_min * 60 + tm_before.tm_sec;
    int sec_after = tm_after.tm_hour * 3600 + tm_after.tm_min * 60 + tm_after.tm_sec;
    int sec_pkt = pkt.hour * 3600 + pkt.minute * 60 + pkt.second;
    if (sec_after >= sec_before)
    {
        BOOST_CHECK_MESSAGE(
            sec_pkt >= sec_before - 2 && sec_pkt <= sec_after + 2,
            "The packet time " << pkt.hour << ':' << pkt.minute << ':' << pkt.second <<
            " is outside the expected window");
    }
}

} // namespace

// The test verifies that the udp_socket_based backend sends a well-formed RFC3164 packet over
// IPv4, and that the packet contents match the expected values.
BOOST_AUTO_TEST_CASE(udp_ipv4_packet_format)
{
    record_view rec = make_record_view();
    udp_send_result res = send_udp_syslog_record(
        false, // IPv4
        sinks::syslog::user,
        sinks::syslog_backend::severity_mapper_type(), // No mapper; the level defaults to info
        rec,
        "test syslog message");

    if (!res.network_available)
    {
        BOOST_TEST_MESSAGE("IPv4 loopback is not available, skipping the test: " << res.skip_reason);
        return;
    }
    BOOST_REQUIRE_MESSAGE(res.received, "Failed to receive the syslog packet: " << res.receive_error);

    parsed_syslog_packet pkt;
    BOOST_REQUIRE_MESSAGE(parse_syslog_packet(res.data.data(), res.data.size(), pkt),
        "The received data is not a valid RFC3164 syslog packet");

    // With no severity mapper installed the level defaults to info; the facility is user.
    BOOST_CHECK_EQUAL(pkt.pri,
        static_cast< int >(sinks::syslog::user) | static_cast< int >(syslog_level::info));
    BOOST_CHECK_EQUAL(pkt.message, std::string("test syslog message"));

    // The host name must match the system host name.
    boost::system::error_code hn_err;
    std::string expected_host = asio::ip::host_name(hn_err);
    if (!hn_err && !expected_host.empty())
        BOOST_CHECK_EQUAL(pkt.hostname, expected_host);
    else
        BOOST_CHECK(!pkt.hostname.empty());

    verify_packet_timestamp(pkt, res.time_before, res.time_after);
}

// The test verifies that the udp_socket_based backend sends a well-formed RFC3164 packet over
// IPv6. The test is skipped with a diagnostic if IPv6 is not available on the system.
BOOST_AUTO_TEST_CASE(udp_ipv6_packet_format)
{
    record_view rec = make_record_view();
    udp_send_result res = send_udp_syslog_record(
        true, // IPv6
        sinks::syslog::user,
        sinks::syslog_backend::severity_mapper_type(), // No mapper; the level defaults to info
        rec,
        "test syslog message over ipv6");

    if (!res.network_available)
    {
        BOOST_TEST_MESSAGE("IPv6 loopback is not available, skipping the test: " << res.skip_reason);
        return;
    }
    BOOST_REQUIRE_MESSAGE(res.received, "Failed to receive the syslog packet: " << res.receive_error);

    parsed_syslog_packet pkt;
    BOOST_REQUIRE_MESSAGE(parse_syslog_packet(res.data.data(), res.data.size(), pkt),
        "The received data is not a valid RFC3164 syslog packet");

    BOOST_CHECK_EQUAL(pkt.pri,
        static_cast< int >(sinks::syslog::user) | static_cast< int >(syslog_level::info));
    BOOST_CHECK_EQUAL(pkt.message, std::string("test syslog message over ipv6"));
    BOOST_CHECK(!pkt.hostname.empty());

    verify_packet_timestamp(pkt, res.time_before, res.time_after);
}

// The test verifies that different syslog facilities and severity levels are correctly encoded
// into the packet priority (PRI = facility | level).
BOOST_AUTO_TEST_CASE(udp_facilities_and_levels)
{
    struct test_case
    {
        syslog_facility facility;
        syslog_level level;
    };
    const test_case cases[] =
    {
        { sinks::syslog::user, sinks::syslog::info },
        { sinks::syslog::mail, sinks::syslog::warning },
        { sinks::syslog::daemon, sinks::syslog::error },
        { sinks::syslog::local0, sinks::syslog::emergency },
        { sinks::syslog::local3, sinks::syslog::notice },
        { sinks::syslog::local7, sinks::syslog::debug }
    };

    for (std::size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
    {
        record_view rec = make_record_view();
        fixed_level_mapper mapper(cases[i].level);
        udp_send_result res = send_udp_syslog_record(
            false, // IPv4
            cases[i].facility,
            sinks::syslog_backend::severity_mapper_type(mapper),
            rec,
            "facility and level test");

        if (!res.network_available)
        {
            BOOST_TEST_MESSAGE("IPv4 loopback is not available, skipping the test: " << res.skip_reason);
            return;
        }
        BOOST_REQUIRE_MESSAGE(res.received, "Failed to receive the syslog packet: " << res.receive_error);

        parsed_syslog_packet pkt;
        BOOST_REQUIRE_MESSAGE(parse_syslog_packet(res.data.data(), res.data.size(), pkt),
            "The received data is not a valid RFC3164 syslog packet");

        int expected_pri = static_cast< int >(cases[i].facility) | static_cast< int >(cases[i].level);
        BOOST_CHECK_MESSAGE(pkt.pri == expected_pri,
            "Case " << i << ": expected PRI " << expected_pri << ", but got " << pkt.pri);
        BOOST_CHECK_EQUAL(pkt.message, std::string("facility and level test"));
    }
}

// The test verifies that a severity mapper installed on the backend is used to determine the
// syslog level encoded into the packet.
BOOST_AUTO_TEST_CASE(udp_severity_mapper_integration)
{
    using mapper_type = sinks::syslog::direct_severity_mapping< int >;
    mapper_type mapper(data::attr1());

    // The attribute value is 4, which the direct mapping converts to the warning level.
    attrs::constant< int > attr(static_cast< int >(syslog_level::warning));
    logging::attribute_set set;
    set[data::attr1()] = attr;
    record_view rec = make_record_view(set);

    udp_send_result res = send_udp_syslog_record(
        false, // IPv4
        sinks::syslog::local2,
        sinks::syslog_backend::severity_mapper_type(mapper),
        rec,
        "severity mapper integration");

    if (!res.network_available)
    {
        BOOST_TEST_MESSAGE("IPv4 loopback is not available, skipping the test: " << res.skip_reason);
        return;
    }
    BOOST_REQUIRE_MESSAGE(res.received, "Failed to receive the syslog packet: " << res.receive_error);

    parsed_syslog_packet pkt;
    BOOST_REQUIRE_MESSAGE(parse_syslog_packet(res.data.data(), res.data.size(), pkt),
        "The received data is not a valid RFC3164 syslog packet");

    int expected_pri = static_cast< int >(sinks::syslog::local2) | static_cast< int >(syslog_level::warning);
    BOOST_CHECK_EQUAL(pkt.pri, expected_pri);
    BOOST_CHECK_EQUAL(pkt.message, std::string("severity mapper integration"));
}

// The test verifies that a message that is too long to fit into a single RFC3164 packet is
// truncated to the 1024-byte limit mandated by the protocol.
BOOST_AUTO_TEST_CASE(udp_message_truncation)
{
    record_view rec = make_record_view();
    std::string long_message(4096, 'x');
    udp_send_result res = send_udp_syslog_record(
        false, // IPv4
        sinks::syslog::user,
        sinks::syslog_backend::severity_mapper_type(),
        rec,
        long_message);

    if (!res.network_available)
    {
        BOOST_TEST_MESSAGE("IPv4 loopback is not available, skipping the test: " << res.skip_reason);
        return;
    }
    BOOST_REQUIRE_MESSAGE(res.received, "Failed to receive the syslog packet: " << res.receive_error);

    // The packet must not exceed the 1024-byte limit.
    BOOST_CHECK_LE(res.data.size(), static_cast< std::size_t >(1024u));

    // The truncated packet must still be parseable, and the message must be a prefix of the
    // original message.
    parsed_syslog_packet pkt;
    BOOST_REQUIRE_MESSAGE(parse_syslog_packet(res.data.data(), res.data.size(), pkt),
        "The truncated packet is not parseable");
    BOOST_CHECK_EQUAL(pkt.pri,
        static_cast< int >(sinks::syslog::user) | static_cast< int >(syslog_level::info));
    BOOST_CHECK(!pkt.message.empty());
    BOOST_CHECK_EQUAL(pkt.message, long_message.substr(0, pkt.message.size()));
}

// The test verifies that the backend rejects a target address whose IP version does not match
// the backend protocol. This does not require any network access.
BOOST_AUTO_TEST_CASE(udp_target_address_ip_version_mismatch)
{
    sinks::syslog_backend backend_v4(
        keywords::use_impl = sinks::syslog::udp_socket_based,
        keywords::ip_version = sinks::v4);
    BOOST_CHECK_THROW(
        backend_v4.set_target_address(asio::ip::address_v6::loopback(), 514u),
        logging::setup_error);

    sinks::syslog_backend backend_v6(
        keywords::use_impl = sinks::syslog::udp_socket_based,
        keywords::ip_version = sinks::v6);
    BOOST_CHECK_THROW(
        backend_v6.set_target_address(asio::ip::address_v4::loopback(), 514u),
        logging::setup_error);
}

// The test verifies that the packet parser is resilient to malformed, truncated, and invalid
// input: it must report an error instead of crashing.
BOOST_AUTO_TEST_CASE(syslog_packet_parser_robustness)
{
    struct malformed_case
    {
        std::string data;
        const char* description;
    };
    const malformed_case cases[] =
    {
        { "", "empty input" },
        { "<", "only an opening angle bracket" },
        { "<14", "PRI without a closing angle bracket" },
        { "<>Dec  5 03:04:05 host msg", "empty PRI" },
        { "<abc>Dec  5 03:04:05 host msg", "non-numeric PRI" },
        { "<14>De", "truncated month" },
        { "<14>Dec 5 03:04:05 host msg", "unpadded single-digit day" },
        { "<14>Dec  5 03:04:05", "truncated before the host name" },
        { "<14>Dec  5 03:04:05 host", "truncated before the message separator" },
        { "<14>Dec  5 99:99:99 host msg", "invalid timestamp" },
        { "<14>Dec 32 03:04:05 host msg", "day out of range" },
        { "<14>Dec  0 03:04:05 host msg", "day zero" },
        { "garbage data that is not a syslog packet at all", "arbitrary garbage" },
        { std::string(2000, '<'), "a long run of angle brackets" }
    };

    for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        parsed_syslog_packet pkt;
        bool parsed = parse_syslog_packet(cases[i].data.data(), cases[i].data.size(), pkt);
        BOOST_CHECK_MESSAGE(!parsed,
            "Case " << i << " (" << cases[i].description << "): the parser accepted a malformed packet");
        if (parsed)
            BOOST_CHECK(pkt.valid);
    }

    // A well-formed packet must be parsed successfully.
    {
        std::string valid = "<14>Dec  5 03:04:05 myhost Hello, world!";
        parsed_syslog_packet pkt;
        BOOST_REQUIRE(parse_syslog_packet(valid.data(), valid.size(), pkt));
        BOOST_CHECK(pkt.valid);
        BOOST_CHECK_EQUAL(pkt.pri, 14);
        BOOST_CHECK_EQUAL(pkt.month, std::string("Dec"));
        BOOST_CHECK_EQUAL(pkt.day, 5);
        BOOST_CHECK_EQUAL(pkt.hour, 3);
        BOOST_CHECK_EQUAL(pkt.minute, 4);
        BOOST_CHECK_EQUAL(pkt.second, 5);
        BOOST_CHECK_EQUAL(pkt.hostname, std::string("myhost"));
        BOOST_CHECK_EQUAL(pkt.message, std::string("Hello, world!"));
    }
}

#endif // !defined(BOOST_LOG_WITHOUT_ASIO)

#if defined(BOOST_LOG_TEST_NATIVE_SYSLOG)

////////////////////////////////////////////////////////////////////////////
//  Native syslog backend tests
//
//  These tests are only created when the native syslog API is available. They rely on the
//  openlog / syslog / closelog interception described at the top of this file, so no running
//  syslog daemon or special system configuration is required.
////////////////////////////////////////////////////////////////////////////

// The test verifies that the native backend calls openlog with the expected ident, option, and
// facility upon construction, calls syslog with the expected priority and message upon consume,
// and calls closelog upon destruction.
BOOST_AUTO_TEST_CASE(native_syslog_basic)
{
    // Take a baseline of the recorded calls so that the assertions below are robust against any
    // state left over from the tests that ran before this one.
    const std::size_t openlog_base = g_native_syslog_recorder.openlog_calls.size();
    const std::size_t syslog_base = g_native_syslog_recorder.syslog_calls.size();
    const unsigned int closelog_base = g_native_syslog_recorder.closelog_calls;

    {
        sinks::syslog_backend backend(
            keywords::use_impl = sinks::syslog::native,
            keywords::facility = sinks::syslog::local3,
            keywords::ident = "boost_log_syslog_test");

        // The first native backend construction calls openlog with the ident, the option 0, and
        // the native facility code. For the local facilities the portable and native codes match.
        BOOST_REQUIRE_EQUAL(g_native_syslog_recorder.openlog_calls.size(), openlog_base + 1u);
        const openlog_record& ol = g_native_syslog_recorder.openlog_calls.back();
        BOOST_CHECK(!ol.ident_was_null);
        BOOST_CHECK_EQUAL(ol.ident, std::string("boost_log_syslog_test"));
        BOOST_CHECK_EQUAL(ol.option, 0);
        BOOST_CHECK_EQUAL(ol.facility, static_cast< int >(sinks::syslog::local3));

        // Consume a record. With no severity mapper installed the level defaults to info.
        record_view rec = make_record_view();
        backend.consume(rec, "hello from the native backend");

        BOOST_REQUIRE_EQUAL(g_native_syslog_recorder.syslog_calls.size(), syslog_base + 1u);
        const syslog_record& sc = g_native_syslog_recorder.syslog_calls.back();
        BOOST_CHECK(sc.plain_string_format);
        BOOST_CHECK_EQUAL(sc.message, std::string("hello from the native backend"));
        BOOST_CHECK_EQUAL(sc.pri,
            static_cast< int >(sinks::syslog::local3) | static_cast< int >(syslog_level::info));
    }

    // Destroying the last native backend calls closelog.
    BOOST_CHECK_EQUAL(g_native_syslog_recorder.closelog_calls, closelog_base + 1u);
}

// The test verifies that a severity mapper installed on the native backend determines the syslog
// level encoded into the syslog priority.
BOOST_AUTO_TEST_CASE(native_syslog_severity_mapping)
{
    using mapper_type = sinks::syslog::direct_severity_mapping< int >;
    mapper_type mapper(data::attr1());

    const std::size_t syslog_base = g_native_syslog_recorder.syslog_calls.size();

    {
        sinks::syslog_backend backend(
            keywords::use_impl = sinks::syslog::native,
            keywords::facility = sinks::syslog::local5,
            keywords::ident = "boost_log_syslog_mapping");
        backend.set_severity_mapper(mapper);

        // A record whose attribute value is 2; the direct mapping converts it to the critical level.
        attrs::constant< int > attr(static_cast< int >(syslog_level::critical));
        logging::attribute_set set;
        set[data::attr1()] = attr;
        record_view rec = make_record_view(set);
        backend.consume(rec, "mapped level record");

        BOOST_REQUIRE_EQUAL(g_native_syslog_recorder.syslog_calls.size(), syslog_base + 1u);
        const syslog_record& sc = g_native_syslog_recorder.syslog_calls.back();
        BOOST_CHECK_EQUAL(sc.pri,
            static_cast< int >(sinks::syslog::local5) | static_cast< int >(syslog_level::critical));
        BOOST_CHECK_EQUAL(sc.message, std::string("mapped level record"));

        // A record without the attribute falls back to the default level (info).
        record_view rec_empty = make_record_view();
        backend.consume(rec_empty, "default level record");

        BOOST_REQUIRE_EQUAL(g_native_syslog_recorder.syslog_calls.size(), syslog_base + 2u);
        const syslog_record& sc2 = g_native_syslog_recorder.syslog_calls.back();
        BOOST_CHECK_EQUAL(sc2.pri,
            static_cast< int >(sinks::syslog::local5) | static_cast< int >(syslog_level::info));
        BOOST_CHECK_EQUAL(sc2.message, std::string("default level record"));
    }
}

#endif // defined(BOOST_LOG_TEST_NATIVE_SYSLOG)

#else // !defined(BOOST_LOG_WITHOUT_SYSLOG) && (!defined(BOOST_LOG_WITHOUT_ASIO) || defined(BOOST_LOG_TEST_NATIVE_SYSLOG))

// When the syslog backend is not available, the test framework's entry point is replaced with a
// dummy main that simply succeeds.
int main()
{
    return 0;
}

#endif // !defined(BOOST_LOG_WITHOUT_SYSLOG) && (!defined(BOOST_LOG_WITHOUT_ASIO) || defined(BOOST_LOG_TEST_NATIVE_SYSLOG))
