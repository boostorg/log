/*
 *          Copyright Andrey Semashev 2007 - 2025.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   text_file_backend.cpp
 * \author Andrey Semashev
 * \date   09.06.2009
 *
 * \brief  This header is the Boost.Log library implementation, see the library documentation
 *         at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 */

#include <boost/log/detail/config.hpp>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <cctype>
#include <cwctype>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <limits>
#if !defined(BOOST_LOG_NO_THREADS)
#include <mutex>
#endif // !defined(BOOST_LOG_NO_THREADS)
#include <list>
#include <string>
#include <locale>
#include <ostream>
#include <sstream>
#include <iterator>
#include <algorithm>
#include <stdexcept>
#include <boost/core/ref.hpp>
#include <boost/optional/optional.hpp>
#include <boost/smart_ptr/make_shared_object.hpp>
#include <boost/enable_shared_from_this.hpp>
#include <boost/throw_exception.hpp>
#include <boost/type_traits/is_same.hpp>
#include <boost/system/error_code.hpp>
#include <boost/system/system_error.hpp>
#include <boost/filesystem/directory.hpp>
#include <boost/filesystem/exception.hpp>
#include <boost/filesystem/path.hpp>
#include <boost/filesystem/fstream.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/intrusive/list.hpp>
#include <boost/intrusive/list_hook.hpp>
#include <boost/intrusive/options.hpp>
#include <boost/date_time/posix_time/posix_time.hpp>
#include <boost/date_time/gregorian/gregorian_types.hpp>
#include <boost/spirit/home/qi/numeric/numeric_utils.hpp>
#include <boost/log/detail/singleton.hpp>
#include <boost/log/detail/light_function.hpp>
#include <boost/log/exceptions.hpp>
#include <boost/log/attributes/time_traits.hpp>
#include <boost/log/sinks/auto_newline_mode.hpp>
#include <boost/log/sinks/text_file_backend.hpp>

#include <boost/log/detail/header.hpp>

namespace qi = boost::spirit::qi;

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace sinks {

namespace {

using filesystem_error = filesystem::filesystem_error;

//! A possible Boost.Filesystem extension - renames or moves the file to the target storage
inline void move_file(filesystem::path const& from, filesystem::path const& to)
{
#if defined(BOOST_FILESYSTEM_WINDOWS_API)
    // On Windows MoveFile already does what we need
    filesystem::rename(from, to);
#else
    // On POSIX rename fails if the target points to a different device
    system::error_code ec;
    filesystem::rename(from, to, ec);
    if (ec)
    {
        if (BOOST_LIKELY(ec.value() == system::errc::cross_device_link))
        {
            // Attempt to manually move the file instead
            filesystem::copy_file(from, to);
            filesystem::remove(from);
        }
        else
        {
            BOOST_THROW_EXCEPTION(filesystem_error("failed to move file to another location", from, to, ec));
        }
    }
#endif
}

using path_string_type = filesystem::path::string_type;
using path_char_type = path_string_type::value_type;

//! An auxiliary traits that contain various constants and functions regarding string and character operations
template< typename CharT >
struct file_char_traits;

template< >
struct file_char_traits< char >
{
    using char_type = char;

    static constexpr char_type percent = '%';
    static constexpr char_type number_placeholder = 'N';
    static constexpr char_type day_placeholder = 'd';
    static constexpr char_type month_placeholder = 'm';
    static constexpr char_type year_placeholder = 'y';
    static constexpr char_type full_year_placeholder = 'Y';
    static constexpr char_type frac_sec_placeholder = 'f';
    static constexpr char_type seconds_placeholder = 'S';
    static constexpr char_type minutes_placeholder = 'M';
    static constexpr char_type hours_placeholder = 'H';
    static constexpr char_type space = ' ';
    static constexpr char_type plus = '+';
    static constexpr char_type minus = '-';
    static constexpr char_type zero = '0';
    static constexpr char_type dot = '.';
    static constexpr char_type newline = '\n';

    static bool is_digit(char c)
    {
        using namespace std;
        return (isdigit(static_cast< unsigned char >(c)) != 0);
    }
    static std::string default_file_name_pattern() { return "%5N.log"; }
};

#if defined(BOOST_NO_CXX17_INLINE_VARIABLES)
constexpr file_char_traits< char >::char_type file_char_traits< char >::percent;
constexpr file_char_traits< char >::char_type file_char_traits< char >::number_placeholder;
constexpr file_char_traits< char >::char_type file_char_traits< char >::day_placeholder;
constexpr file_char_traits< char >::char_type file_char_traits< char >::month_placeholder;
constexpr file_char_traits< char >::char_type file_char_traits< char >::year_placeholder;
constexpr file_char_traits< char >::char_type file_char_traits< char >::full_year_placeholder;
constexpr file_char_traits< char >::char_type file_char_traits< char >::frac_sec_placeholder;
constexpr file_char_traits< char >::char_type file_char_traits< char >::seconds_placeholder;
constexpr file_char_traits< char >::char_type file_char_traits< char >::minutes_placeholder;
constexpr file_char_traits< char >::char_type file_char_traits< char >::hours_placeholder;
constexpr file_char_traits< char >::char_type file_char_traits< char >::space;
constexpr file_char_traits< char >::char_type file_char_traits< char >::plus;
constexpr file_char_traits< char >::char_type file_char_traits< char >::minus;
constexpr file_char_traits< char >::char_type file_char_traits< char >::zero;
constexpr file_char_traits< char >::char_type file_char_traits< char >::dot;
constexpr file_char_traits< char >::char_type file_char_traits< char >::newline;
#endif // defined(BOOST_NO_CXX17_INLINE_VARIABLES)

template< >
struct file_char_traits< wchar_t >
{
    using char_type = wchar_t;

    static constexpr char_type percent = L'%';
    static constexpr char_type number_placeholder = L'N';
    static constexpr char_type day_placeholder = L'd';
    static constexpr char_type month_placeholder = L'm';
    static constexpr char_type year_placeholder = L'y';
    static constexpr char_type full_year_placeholder = L'Y';
    static constexpr char_type frac_sec_placeholder = L'f';
    static constexpr char_type seconds_placeholder = L'S';
    static constexpr char_type minutes_placeholder = L'M';
    static constexpr char_type hours_placeholder = L'H';
    static constexpr char_type space = L' ';
    static constexpr char_type plus = L'+';
    static constexpr char_type minus = L'-';
    static constexpr char_type zero = L'0';
    static constexpr char_type dot = L'.';
    static constexpr char_type newline = L'\n';

    static bool is_digit(wchar_t c)
    {
        using namespace std;
        return (iswdigit(c) != 0);
    }
    static std::wstring default_file_name_pattern() { return L"%5N.log"; }
};

#if defined(BOOST_NO_CXX17_INLINE_VARIABLES)
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::percent;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::number_placeholder;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::day_placeholder;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::month_placeholder;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::year_placeholder;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::full_year_placeholder;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::frac_sec_placeholder;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::seconds_placeholder;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::minutes_placeholder;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::hours_placeholder;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::space;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::plus;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::minus;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::zero;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::dot;
constexpr file_char_traits< wchar_t >::char_type file_char_traits< wchar_t >::newline;
#endif // defined(BOOST_NO_CXX17_INLINE_VARIABLES)

//! Date and time formatter
class date_and_time_formatter
{
public:
    using result_type = path_string_type;

private:
    using time_facet_type = date_time::time_facet< posix_time::ptime, path_char_type >;

private:
    mutable time_facet_type m_facet;
    mutable std::basic_ostringstream< path_char_type > m_stream;

public:
    //! Constructor
    date_and_time_formatter() : m_facet(1u)
    {
    }
    //! Copy constructor
    date_and_time_formatter(date_and_time_formatter const& that) : m_facet(1u)
    {
    }

    date_and_time_formatter& operator= (date_and_time_formatter const&) = delete;

    //! The method formats the current date and time according to the format string str and writes the result into it
    path_string_type operator()(path_string_type const& pattern, unsigned int counter) const
    {
        m_facet.format(pattern.c_str());
        m_stream.str(path_string_type());
        // Note: the regular operator<< fails because std::use_facet fails to find the facet in the locale because
        // the facet type in Boost.DateTime has hidden visibility. See this ticket:
        // https://svn.boost.org/trac/boost/ticket/11707
        std::ostreambuf_iterator< path_char_type > sbuf_it(m_stream);
        m_facet.put(sbuf_it, m_stream, m_stream.fill(), boost::log::attributes::local_time_traits::get_clock());
        if (m_stream.good())
        {
            return m_stream.str();
        }
        else
        {
            m_stream.clear();
            return pattern;
        }
    }
};

//! The functor formats the file counter into the file name
class file_counter_formatter
{
public:
    using result_type = path_string_type;

private:
    //! The position in the pattern where the file counter placeholder is
    path_string_type::size_type m_file_counter_position;
    //! File counter width
    unsigned int m_width;

public:
    //! Initializing constructor
    file_counter_formatter(path_string_type::size_type pos, unsigned int width) :
        m_file_counter_position(pos),
        m_width(width)
    {
    }
    //! Copy constructor
    file_counter_formatter(file_counter_formatter const& that) :
        m_file_counter_position(that.m_file_counter_position),
        m_width(that.m_width)
    {
    }

    file_counter_formatter& operator= (file_counter_formatter const&) = delete;

    //! The function formats the file counter into the file name
    path_string_type operator()(path_string_type const& pattern, unsigned int counter) const
    {
        using traits_t = file_char_traits< path_char_type >;

        // Perform formatting that does not depend on the locale. This is important to be able to parse the counter match_pattern.
        path_char_type buf[(std::numeric_limits< unsigned int >::digits10 + 1u) < 64u ? 64u : (std::numeric_limits< unsigned int >::digits10 + 1u)];
        path_char_type* e = buf + sizeof(buf) / sizeof(*buf);
        path_char_type* p = e;
        do
        {
            --p;
            *p = traits_t::zero + (counter % 10u);
            counter /= 10u;
        }
        while (counter > 0u);

        while (static_cast< std::size_t >(e - p) < m_width && p > buf)
        {
            --p;
            *p = traits_t::zero;
        }

        path_string_type file_name = pattern;

        typename path_string_type::size_type const size = static_cast< typename path_string_type::size_type >(e - p);
        file_name.insert(m_file_counter_position, p, size);

        if (size < m_width)
            file_name.insert(m_file_counter_position, static_cast< typename path_string_type::size_type >(m_width - size), traits_t::zero);

        return file_name;
    }
};

//! The function returns the pattern as the file name
class empty_formatter
{
public:
    using result_type = path_string_type;

private:
    path_string_type m_pattern;

public:
    //! Initializing constructor
    explicit empty_formatter(path_string_type const& pattern) : m_pattern(pattern)
    {
    }
    //! Copy constructor
    empty_formatter(empty_formatter const& that) : m_pattern(that.m_pattern)
    {
    }

    empty_formatter& operator= (empty_formatter const&) = delete;

    //! The function returns the pattern as the file name
    path_string_type const& operator() (unsigned int) const
    {
        return m_pattern;
    }
};

//! The function parses the format placeholder for file counter
bool parse_counter_placeholder(path_string_type::const_iterator& it, path_string_type::const_iterator end, unsigned int& width)
{
    using width_extract = qi::extract_uint< unsigned int, 10, 1, -1 >;
    using traits_t = file_char_traits< path_char_type >;
    if (it == end)
        return false;

    path_char_type c = *it;
    if (c == traits_t::zero || c == traits_t::space || c == traits_t::plus || c == traits_t::minus)
    {
        // Skip filler and alignment specification
        ++it;
        if (it == end)
            return false;
        c = *it;
    }

    if (traits_t::is_digit(c))
    {
        // Parse width
        if (!width_extract::call(it, end, width))
            return false;
        if (it == end)
            return false;
        c = *it;
    }

    if (c == traits_t::dot)
    {
        // Skip precision
        ++it;
        while (it != end && traits_t::is_digit(*it))
            ++it;
        if (it == end)
            return false;
        c = *it;
    }

    if (c == traits_t::number_placeholder)
    {
        ++it;
        return true;
    }

    return false;
}

//! The function matches the file name and the pattern
bool match_pattern(path_string_type const& file_name, path_string_type const& pattern, unsigned int& file_counter, bool& file_counter_parsed)
{
    using file_counter_extract = qi::extract_uint< unsigned int, 10, 1, -1 >;
    using traits_t = file_char_traits< path_char_type >;

    struct local
    {
        // Verifies that the string contains exactly n digits
        static bool scan_digits(path_string_type::const_iterator& it, path_string_type::const_iterator end, std::ptrdiff_t n)
        {
            for (; n > 0; --n)
            {
                if (it == end)
                    return false;
                path_char_type c = *it++;
                if (!traits_t::is_digit(c))
                    return false;
            }
            return true;
        }
    };

    path_string_type::const_iterator
        f_it = file_name.begin(),
        f_end = file_name.end(),
        p_it = pattern.begin(),
        p_end = pattern.end();
    bool placeholder_expected = false;
    while (f_it != f_end && p_it != p_end)
    {
        path_char_type p_c = *p_it, f_c = *f_it;
        if (!placeholder_expected)
        {
            if (p_c == traits_t::percent)
            {
                placeholder_expected = true;
                ++p_it;
            }
            else if (p_c == f_c)
            {
                ++p_it;
                ++f_it;
            }
            else
                return false;
        }
        else
        {
            switch (p_c)
            {
            case traits_t::percent: // An escaped '%'
                if (p_c == f_c)
                {
                    ++p_it;
                    ++f_it;
                    break;
                }
                else
                    return false;

            case traits_t::seconds_placeholder: // Date/time components with 2-digits width
            case traits_t::minutes_placeholder:
            case traits_t::hours_placeholder:
            case traits_t::day_placeholder:
            case traits_t::month_placeholder:
            case traits_t::year_placeholder:
                if (!local::scan_digits(f_it, f_end, 2))
                    return false;
                ++p_it;
                break;

            case traits_t::full_year_placeholder: // Date/time components with 4-digits width
                if (!local::scan_digits(f_it, f_end, 4))
                    return false;
                ++p_it;
                break;

            case traits_t::frac_sec_placeholder: // Fraction seconds width is configuration-dependent
                using posix_resolution_traits = posix_time::time_res_traits;
                if (!local::scan_digits(f_it, f_end, posix_resolution_traits::num_fractional_digits()))
                {
                    return false;
                }
                ++p_it;
                break;

            default: // This should be the file counter placeholder or some unsupported placeholder
                {
                    path_string_type::const_iterator p = p_it;
                    unsigned int width = 0;
                    if (!parse_counter_placeholder(p, p_end, width))
                    {
                        BOOST_THROW_EXCEPTION(std::invalid_argument("Unsupported placeholder used in pattern for file scanning"));
                    }

                    // Find where the file number ends
                    path_string_type::const_iterator f = f_it;
                    if (!local::scan_digits(f, f_end, width))
                        return false;
                    while (f != f_end && traits_t::is_digit(*f))
                        ++f;

                    if (!file_counter_extract::call(f_it, f, file_counter))
                        return false;

                    file_counter_parsed = true;
                    p_it = p;
                }
                break;
            }

            placeholder_expected = false;
        }
    }

    if (p_it == p_end)
    {
        if (f_it != f_end)
        {
            // The actual file name may end with an additional counter
            // that is added by the collector in case if file name clash
            return local::scan_digits(f_it, f_end, std::distance(f_it, f_end));
        }
        else
            return true;
    }
    else
        return false;
}

//! The function parses file name pattern and splits it into path and filename and creates a function object that will generate the actual filename from the pattern
void parse_file_name_pattern
(
    filesystem::path const& pattern,
    filesystem::path& storage_dir,
    filesystem::path& file_name_pattern,
    boost::log::aux::light_function< path_string_type (unsigned int) >& file_name_generator,
    bool& has_file_counter
)
{
    // Note: avoid calling Boost.Filesystem functions that involve path::codecvt()
    // https://svn.boost.org/trac/boost/ticket/9119

    using traits_t = file_char_traits< path_char_type >;

    file_name_pattern = pattern.filename();
    path_string_type name_pattern = file_name_pattern.native();
    storage_dir = filesystem::absolute(pattern.parent_path());

    // Let's try to find the file counter placeholder
    unsigned int placeholder_count = 0;
    unsigned int width = 0;
    bool counter_found = false;
    path_string_type::size_type counter_pos = 0;
    path_string_type::const_iterator end = name_pattern.end();
    path_string_type::const_iterator it = name_pattern.begin();

    do
    {
        it = std::find(it, end, traits_t::percent);
        if (it == end)
            break;
        path_string_type::const_iterator placeholder_begin = it++;
        if (it == end)
            break;
        if (*it == traits_t::percent)
        {
            // An escaped percent detected
            ++it;
            continue;
        }

        ++placeholder_count;

        if (!counter_found)
        {
            path_string_type::const_iterator it2 = it;
            if (parse_counter_placeholder(it2, end, width))
            {
                // We've found the file counter placeholder in the pattern
                counter_found = true;
                counter_pos = placeholder_begin - name_pattern.begin();
                name_pattern.erase(counter_pos, it2 - placeholder_begin);
                --placeholder_count;
                it = name_pattern.begin() + counter_pos;
                end = name_pattern.end();
            }
        }
    }
    while (it != end);

    // Construct the formatter functor
    if (placeholder_count > 0)
    {
        if (counter_found)
        {
            // Both counter and date/time placeholder in the pattern
#if !defined(BOOST_NO_CXX14_INITIALIZED_LAMBDA_CAPTURES)
            file_name_generator = [date_and_time_fmt = date_and_time_formatter(), file_counter_fmt = file_counter_formatter(counter_pos, width), name_pattern](unsigned int counter)
                { return date_and_time_fmt(file_counter_fmt(name_pattern, counter), counter); };
#else
            date_and_time_formatter date_and_time_fmt;
            file_counter_formatter file_counter_fmt(counter_pos, width);
            file_name_generator = [date_and_time_fmt, file_counter_fmt, name_pattern](unsigned int counter)
                { return date_and_time_fmt(file_counter_fmt(name_pattern, counter), counter); };
#endif
        }
        else
        {
            // Only date/time placeholders in the pattern
#if !defined(BOOST_NO_CXX14_INITIALIZED_LAMBDA_CAPTURES)
            file_name_generator = [date_and_time_fmt = date_and_time_formatter(), name_pattern](unsigned int counter)
                { return date_and_time_fmt(name_pattern, counter); };
#else
            date_and_time_formatter date_and_time_fmt;
            file_name_generator = [date_and_time_fmt, name_pattern](unsigned int counter)
                { return date_and_time_fmt(name_pattern, counter); };
#endif
        }
    }
    else if (counter_found)
    {
        // Only counter placeholder in the pattern
#if !defined(BOOST_NO_CXX14_INITIALIZED_LAMBDA_CAPTURES)
        file_name_generator = [file_counter_fmt = file_counter_formatter(counter_pos, width), name_pattern](unsigned int counter)
            { return file_counter_fmt(name_pattern, counter); };
#else
        file_counter_formatter file_counter_fmt(counter_pos, width);
        file_name_generator = [file_counter_fmt, name_pattern](unsigned int counter)
            { return file_counter_fmt(name_pattern, counter); };
#endif
    }
    else
    {
        // No placeholders detected
        file_name_generator = empty_formatter(name_pattern);
    }

    has_file_counter = counter_found;
}


class file_collector_repository;

//! Type of the hook used for sequencing file collectors
using file_collector_hook = intrusive::list_base_hook<
    intrusive::link_mode< intrusive::safe_link >
>;

//! Log file collector implementation
class file_collector :
    public file::collector,
    public file_collector_hook,
    public enable_shared_from_this< file_collector >
{
private:
    //! Information about a single stored file
    struct file_info
    {
        //! Ordering predicate by timestamp
        struct order_by_timestamp
        {
            using result_type = bool;

            result_type operator()(file_info const& left, file_info const& right) const noexcept
            {
                return left.m_time_stamp < right.m_time_stamp;
            }
        };

        //! Predicate for testing if a file_info refers to a file equivalent to another path
        class equivalent_file
        {
        public:
            using result_type = bool;

        private:
            filesystem::path const& m_path;

        public:
            explicit equivalent_file(filesystem::path const& path) noexcept :
                m_path(path)
            {
            }

            result_type operator()(file_info const& info) const
            {
                return filesystem::equivalent(info.m_path, m_path);
            }
        };

        std::uintmax_t m_size;
        std::time_t m_time_stamp;
        filesystem::path m_path;
    };
    //! A list of the stored files
    using file_list = std::list< file_info >;
    //! The string type compatible with the universal path type
    using path_string_type = filesystem::path::string_type;

private:
    //! A reference to the repository this collector belongs to
    shared_ptr< file_collector_repository > m_repository;

#if !defined(BOOST_LOG_NO_THREADS)
    //! Synchronization mutex
    std::mutex m_mutex;
#endif // !defined(BOOST_LOG_NO_THREADS)

    //! Total file size upper limit
    std::uintmax_t m_max_size;
    //! Free space lower limit
    std::uintmax_t m_min_free_space;
    //! File count upper limit
    std::uintmax_t m_max_files;

    //! The current path at the point when the collector is created
    /*
     * The special member is required to calculate absolute paths with no
     * dependency on the current path for the application, which may change
     */
    const filesystem::path m_base_path;
    //! Target directory to store files to
    filesystem::path m_storage_dir;

    //! The list of stored files
    file_list m_files;
    //! Total size of the stored files
    std::uintmax_t m_total_size;

public:
    //! Constructor
    file_collector(
        shared_ptr< file_collector_repository > const& repo,
        filesystem::path const& target_dir,
        std::uintmax_t max_size,
        std::uintmax_t min_free_space,
        std::uintmax_t max_files);

    //! Destructor
    ~file_collector() override;

    //! The function stores the specified file in the storage
    void store_file(filesystem::path const& file_name) override;

    //! The function checks if the specified path refers to an existing file in the storage
    bool is_in_storage(filesystem::path const& src_path) const override;

    //! Scans the target directory for the files that have already been stored
    file::scan_result scan_for_files(file::scan_method method, filesystem::path const& pattern) override;

    //! The function updates storage restrictions
    void update(std::uintmax_t max_size, std::uintmax_t min_free_space, std::uintmax_t max_files);

    //! The function checks if the directory is governed by this collector
    bool is_governed(filesystem::path const& dir) const
    {
        return filesystem::equivalent(m_storage_dir, dir);
    }

private:
    //! Makes relative path absolute with respect to the base path
    filesystem::path make_absolute(filesystem::path const& p) const
    {
        return filesystem::absolute(p, m_base_path);
    }
    //! Acquires file name string from the path
    static path_string_type filename_string(filesystem::path const& p)
    {
        return p.filename().string< path_string_type >();
    }
};


//! The singleton of the list of file collectors
class file_collector_repository :
    public log::aux::lazy_singleton< file_collector_repository, shared_ptr< file_collector_repository > >
{
private:
    //! Base type
    using base_type = log::aux::lazy_singleton< file_collector_repository, shared_ptr< file_collector_repository > >;
    friend base_type;

    //! The type of the list of collectors
    using file_collectors = intrusive::list<
        file_collector,
        intrusive::base_hook< file_collector_hook >
    >;

private:
#if !defined(BOOST_LOG_NO_THREADS)
    //! Synchronization mutex
    std::mutex m_mutex;
#endif // !defined(BOOST_LOG_NO_THREADS)
    //! The list of file collectors
    file_collectors m_collectors;

public:
    //! Finds or creates a file collector
    shared_ptr< file::collector > get_collector(
        filesystem::path const& target_dir, std::uintmax_t max_size, std::uintmax_t min_free_space, std::uintmax_t max_files);

    //! Removes the file collector from the list
    void remove_collector(file_collector* p);

private:
    //! Initializes the singleton instance
    static void init_instance()
    {
        base_type::get_instance() = boost::make_shared< file_collector_repository >();
    }
};

//! Constructor
file_collector::file_collector(
    shared_ptr< file_collector_repository > const& repo,
    filesystem::path const& target_dir,
    std::uintmax_t max_size,
    std::uintmax_t min_free_space,
    std::uintmax_t max_files
) :
    m_repository(repo),
    m_max_size(max_size),
    m_min_free_space(min_free_space),
    m_max_files(max_files),
    m_base_path(filesystem::current_path()),
    m_total_size(0)
{
    m_storage_dir = make_absolute(target_dir);
    filesystem::create_directories(m_storage_dir);
}

//! Destructor
file_collector::~file_collector()
{
    m_repository->remove_collector(this);
}

//! The function stores the specified file in the storage
void file_collector::store_file(filesystem::path const& src_path)
{
    // NOTE FOR THE FOLLOWING CODE:
    // Avoid using Boost.Filesystem functions that would call path::codecvt(). store_file() can be called
    // at process termination, and the global codecvt facet can already be destroyed at this point.
    // https://svn.boost.org/trac/boost/ticket/8642

    // Let's construct the new file name
    file_info info;
    info.m_time_stamp = filesystem::last_write_time(src_path);
    info.m_size = filesystem::file_size(src_path);

    const filesystem::path file_name_path = src_path.filename();
    path_string_type const& file_name = file_name_path.native();
    info.m_path = m_storage_dir / file_name_path;

    // Check if the file is already in the target directory
    filesystem::path src_dir = src_path.has_parent_path() ?
        filesystem::system_complete(src_path.parent_path()) :
        m_base_path;
    const bool is_in_target_dir = filesystem::equivalent(src_dir, m_storage_dir);
    if (!is_in_target_dir)
    {
        if (filesystem::exists(info.m_path))
        {
            // If the file already exists, try to mangle the file name
            // to ensure there's no conflict. I'll need to make this customizable some day.
            file_counter_formatter formatter(file_name.size(), 5);
            unsigned int n = 0;
            while (true)
            {
                path_string_type alt_file_name = formatter(file_name, n);
                info.m_path = m_storage_dir / filesystem::path(alt_file_name);
                if (!filesystem::exists(info.m_path))
                    break;

                if (BOOST_UNLIKELY(n == (std::numeric_limits< unsigned int >::max)()))
                {
                    BOOST_THROW_EXCEPTION(filesystem_error(
                        "Target file exists and an unused fallback file name could not be found",
                        info.m_path,
                        system::error_code(system::errc::io_error, system::generic_category())));
                }

                ++n;
            }
        }

        // The directory should have been created in constructor, but just in case it got deleted since then...
        filesystem::create_directories(m_storage_dir);
    }

    BOOST_LOG_EXPR_IF_MT(std::lock_guard< std::mutex > lock(m_mutex);)

    file_list::iterator it = m_files.begin();
    const file_list::iterator end = m_files.end();
    if (is_in_target_dir)
    {
        // If the sink writes log file into the target dir (is_in_target_dir == true), it is possible that after scanning
        // an old file entry refers to the file that is picked up by the sink for writing. Later on, the sink attempts
        // to store the file in the storage. At best, this would result in duplicate file entries. At worst, if the storage
        // limits trigger a deletion and this file get deleted, we may have an entry that refers to no actual file. In any case,
        // the total size of files in the storage will be incorrect. Here we work around this problem and simply remove
        // the old file entry without removing the file. The entry will be re-added to the list later.
        while (it != end)
        {
            system::error_code ec;
            if (filesystem::equivalent(it->m_path, info.m_path, ec))
            {
                m_total_size -= it->m_size;
                m_files.erase(it);
                break;
            }
            else
            {
                ++it;
            }
        }

        it = m_files.begin();
    }

    // Check if an old file should be erased
    std::uintmax_t free_space = m_min_free_space ? filesystem::space(m_storage_dir).available : static_cast< std::uintmax_t >(0);
    while (it != end &&
        (m_total_size + info.m_size > m_max_size || (m_min_free_space && m_min_free_space > free_space) || m_max_files <= m_files.size()))
    {
        file_info& old_info = *it;
        system::error_code ec;
        filesystem::file_status status = filesystem::status(old_info.m_path, ec);

        if (status.type() == filesystem::regular_file)
        {
            try
            {
                filesystem::remove(old_info.m_path);
                // Free space has to be queried as it may not increase equally
                // to the erased file size on compressed filesystems
                if (m_min_free_space)
                    free_space = filesystem::space(m_storage_dir).available;
                m_total_size -= old_info.m_size;
                it = m_files.erase(it);
            }
            catch (system::system_error&)
            {
                // Can't erase the file. Maybe it's locked? Never mind...
                ++it;
            }
        }
        else
        {
            // If it's not a file or is absent, just remove it from the list
            m_total_size -= old_info.m_size;
            it = m_files.erase(it);
        }
    }

    if (!is_in_target_dir)
    {
        // Move/rename the file to the target storage
        move_file(src_path, info.m_path);
    }

    m_files.push_back(info);
    m_total_size += info.m_size;
}

//! The function checks if the specified path refers to an existing file in the storage
bool file_collector::is_in_storage(filesystem::path const& src_path) const
{
    const filesystem::path file_name_path = src_path.filename();
    const filesystem::path trg_path = m_storage_dir / file_name_path;

    // Check if the file is already in the target directory
    system::error_code ec;
    filesystem::path src_dir = src_path.has_parent_path() ?
        filesystem::system_complete(src_path.parent_path(), ec) :
        m_base_path;
    if (ec)
        return false;

    filesystem::file_status status = filesystem::status(trg_path, ec);
    if (ec || status.type() != filesystem::regular_file)
        return false;
    bool equiv = filesystem::equivalent(src_dir / file_name_path, trg_path, ec);
    if (ec)
        return false;

    return equiv;
}

//! Scans the target directory for the files that have already been stored
file::scan_result file_collector::scan_for_files(file::scan_method method, filesystem::path const& pattern)
{
    file::scan_result result;
    if (method != file::no_scan)
    {
        filesystem::path dir = m_storage_dir;
        path_string_type mask;
        if (method == file::scan_matching)
        {
            mask = filename_string(pattern);
            if (pattern.has_parent_path())
                dir = make_absolute(pattern.parent_path());
        }

        system::error_code ec;
        filesystem::file_status status = filesystem::status(dir, ec);
        if (status.type() == filesystem::directory_file)
        {
            BOOST_LOG_EXPR_IF_MT(std::lock_guard< std::mutex > lock(m_mutex);)

            file_list files;
            filesystem::directory_iterator it(dir), end;
            std::uintmax_t total_size = 0u;
            for (; it != end; ++it)
            {
                filesystem::directory_entry const& dir_entry = *it;
                file_info info;
                info.m_path = dir_entry.path();
                if (dir_entry.is_regular_file(ec))
                {
                    // Check that the file name matches the pattern
                    unsigned int file_number = 0u;
                    bool file_number_parsed = false;
                    if (method != file::scan_matching ||
                        match_pattern(filename_string(info.m_path), mask, file_number, file_number_parsed))
                    {
                        // Check that there are no duplicates in the resulting list
                        if (std::find_if(m_files.begin(), m_files.end(), file_info::equivalent_file(info.m_path)) == m_files.end())
                        {
                            info.m_size = filesystem::file_size(info.m_path);
                            total_size += info.m_size;
                            info.m_time_stamp = filesystem::last_write_time(info.m_path);
                            files.push_back(info);
                            ++result.found_count;

                            // Test that the file_number >= result.last_file_counter accounting for the integer overflow
                            if (file_number_parsed && (!result.last_file_counter || (file_number - *result.last_file_counter) < ((~0u) ^ ((~0u) >> 1u))))
                                result.last_file_counter = file_number;
                        }
                    }
                }
            }

            // Sort files chronologically
            m_files.splice(m_files.end(), files);
            m_total_size += total_size;
            m_files.sort(file_info::order_by_timestamp());
        }
    }

    return result;
}

//! The function updates storage restrictions
void file_collector::update(std::uintmax_t max_size, std::uintmax_t min_free_space, std::uintmax_t max_files)
{
    BOOST_LOG_EXPR_IF_MT(std::lock_guard< std::mutex > lock(m_mutex);)

    m_max_size = (std::min)(m_max_size, max_size);
    m_min_free_space = (std::max)(m_min_free_space, min_free_space);
    m_max_files = (std::min)(m_max_files, max_files);
}


//! Finds or creates a file collector
shared_ptr< file::collector > file_collector_repository::get_collector(
    filesystem::path const& target_dir, std::uintmax_t max_size, std::uintmax_t min_free_space, std::uintmax_t max_files)
{
    BOOST_LOG_EXPR_IF_MT(std::lock_guard< std::mutex > lock(m_mutex);)

    file_collectors::iterator it = std::find_if(m_collectors.begin(), m_collectors.end(),
        [&target_dir](file_collector const& collector) { return collector.is_governed(target_dir); });
    shared_ptr< file_collector > p;
    if (it != m_collectors.end()) try
    {
        // This may throw if the collector is being currently destroyed
        p = it->shared_from_this();
        p->update(max_size, min_free_space, max_files);
    }
    catch (bad_weak_ptr&)
    {
    }

    if (!p)
    {
        p = boost::make_shared< file_collector >(
            file_collector_repository::get(), target_dir, max_size, min_free_space, max_files);
        m_collectors.push_back(*p);
    }

    return p;
}

//! Removes the file collector from the list
void file_collector_repository::remove_collector(file_collector* p)
{
    BOOST_LOG_EXPR_IF_MT(std::lock_guard< std::mutex > lock(m_mutex);)
    m_collectors.erase(m_collectors.iterator_to(*p));
}

//! Checks if the time point is valid
void check_time_point_validity(unsigned char hour, unsigned char minute, unsigned char second)
{
    if (BOOST_UNLIKELY(hour >= 24))
    {
        std::ostringstream strm;
        strm << "Time point hours value is out of range: " << static_cast< unsigned int >(hour);
        BOOST_THROW_EXCEPTION(std::out_of_range(strm.str()));
    }
    if (BOOST_UNLIKELY(minute >= 60))
    {
        std::ostringstream strm;
        strm << "Time point minutes value is out of range: " << static_cast< unsigned int >(minute);
        BOOST_THROW_EXCEPTION(std::out_of_range(strm.str()));
    }
    if (BOOST_UNLIKELY(second >= 60))
    {
        std::ostringstream strm;
        strm << "Time point seconds value is out of range: " << static_cast< unsigned int >(second);
        BOOST_THROW_EXCEPTION(std::out_of_range(strm.str()));
    }
}

} // namespace

namespace file {

namespace aux {

    //! Creates and returns a file collector with the specified parameters
    BOOST_LOG_API shared_ptr< collector > make_collector(
        filesystem::path const& target_dir,
        std::uintmax_t max_size,
        std::uintmax_t min_free_space,
        std::uintmax_t max_files)
    {
        return file_collector_repository::get()->get_collector(target_dir, max_size, min_free_space, max_files);
    }

} // namespace aux

//! Creates a rotation time point of every day at the specified time
BOOST_LOG_API rotation_at_time_point::rotation_at_time_point(
    unsigned char hour,
    unsigned char minute,
    unsigned char second
) :
    m_day(0),
    m_day_kind(not_specified),
    m_hour(hour),
    m_minute(minute),
    m_second(second),
    m_previous(date_time::not_a_date_time)
{
    check_time_point_validity(hour, minute, second);
}

//! Creates a rotation time point of each specified weekday at the specified time
BOOST_LOG_API rotation_at_time_point::rotation_at_time_point(
    date_time::weekdays wday,
    unsigned char hour,
    unsigned char minute,
    unsigned char second
) :
    m_day(static_cast< unsigned char >(wday)),
    m_day_kind(weekday),
    m_hour(hour),
    m_minute(minute),
    m_second(second),
    m_previous(date_time::not_a_date_time)
{
    check_time_point_validity(hour, minute, second);
}

//! Creates a rotation time point of each specified day of month at the specified time
BOOST_LOG_API rotation_at_time_point::rotation_at_time_point(
    gregorian::greg_day mday,
    unsigned char hour,
    unsigned char minute,
    unsigned char second
) :
    m_day(static_cast< unsigned char >(mday.as_number())),
    m_day_kind(monthday),
    m_hour(hour),
    m_minute(minute),
    m_second(second),
    m_previous(date_time::not_a_date_time)
{
    check_time_point_validity(hour, minute, second);
}

//! Checks if it's time to rotate the file
BOOST_LOG_API bool rotation_at_time_point::operator()() const
{
    bool result = false;
    posix_time::time_duration rotation_time(
        static_cast< posix_time::time_duration::hour_type >(m_hour),
        static_cast< posix_time::time_duration::min_type >(m_minute),
        static_cast< posix_time::time_duration::sec_type >(m_second));
    posix_time::ptime now = posix_time::second_clock::local_time();

    if (m_previous.is_special())
    {
        m_previous = now;
        return false;
    }

    const bool time_of_day_passed = rotation_time.total_seconds() <= m_previous.time_of_day().total_seconds();
    switch (static_cast< day_kind >(m_day_kind))
    {
    case not_specified:
        {
            // The rotation takes place every day at the specified time
            gregorian::date previous_date = m_previous.date();
            if (time_of_day_passed)
                previous_date += gregorian::days(1);
            posix_time::ptime next(previous_date, rotation_time);
            result = (now >= next);
        }
        break;

    case weekday:
        {
            // The rotation takes place on the specified week day at the specified time
            gregorian::date previous_date = m_previous.date(), next_date = previous_date;
            int weekday = m_day, previous_weekday = static_cast< int >(previous_date.day_of_week().as_number());
            next_date += gregorian::days(weekday - previous_weekday);
            if (weekday < previous_weekday || (weekday == previous_weekday && time_of_day_passed))
            {
                next_date += gregorian::weeks(1);
            }

            posix_time::ptime next(next_date, rotation_time);
            result = (now >= next);
        }
        break;

    case monthday:
        {
            // The rotation takes place on the specified day of month at the specified time
            gregorian::date previous_date = m_previous.date();
            gregorian::date::day_type monthday = static_cast< gregorian::date::day_type >(m_day),
                previous_monthday = previous_date.day();
            gregorian::date next_date(previous_date.year(), previous_date.month(), monthday);
            if (monthday < previous_monthday || (monthday == previous_monthday && time_of_day_passed))
            {
                next_date += gregorian::months(1);
            }

            posix_time::ptime next(next_date, rotation_time);
            result = (now >= next);
        }
        break;

    default:
        break;
    }

    if (result)
        m_previous = now;

    return result;
}

//! Checks if it's time to rotate the file
BOOST_LOG_API bool rotation_at_time_interval::operator()() const
{
    bool result = false;
    posix_time::ptime now = posix_time::second_clock::universal_time();
    if (m_previous.is_special())
    {
        m_previous = now;
        return false;
    }

    result = (now - m_previous) >= m_interval;

    if (result)
        m_previous = now;

    return result;
}

} // namespace file

////////////////////////////////////////////////////////////////////////////////
//  File sink backend implementation
////////////////////////////////////////////////////////////////////////////////
//! Sink implementation data
struct text_file_backend::implementation
{
    //! File name pattern
    filesystem::path m_file_name_pattern;
    //! Directory to store files in
    filesystem::path m_storage_dir;
    //! File name generator (according to m_file_name_pattern)
    boost::log::aux::light_function< path_string_type (unsigned int) > m_file_name_generator;
    //! The flag indicates whether m_file_name_pattern has a file counter placeholder
    bool m_file_name_pattern_has_counter;

    //! Target file name pattern
    filesystem::path m_target_file_name_pattern;
    //! Target directory to store files in
    filesystem::path m_target_storage_dir;
    //! Target file name generator (according to m_target_file_name_pattern)
    boost::log::aux::light_function< path_string_type (unsigned int) > m_target_file_name_generator;

    //! Counter to use in file names
    unsigned int m_file_counter;

    //! File open mode
    std::ios_base::openmode m_file_open_mode;

    //! Current file name
    filesystem::path m_file_name;
    //! File stream
    filesystem::ofstream m_file;
    //! Characters written
    std::uintmax_t m_characters_written;

    //! File collector functional object
    shared_ptr< file::collector > m_file_collector;
    //! File open handler
    open_handler_type m_open_handler;
    //! File close handler
    close_handler_type m_close_handler;

    //! The maximum temp file size, in characters written to the stream
    std::uintmax_t m_file_rotation_size;
    //! Time-based rotation predicate
    time_based_rotation_predicate m_time_based_rotation;
    //! Indicates whether to append a trailing newline after every log record
    auto_newline_mode m_auto_newline_mode;
    //! The flag shows if every written record should be flushed
    bool m_auto_flush;
    //! The flag indicates whether the final rotation should be performed
    bool m_final_rotation_enabled;

    //! The flag indicates that \c m_file_counter is set to the last used counter value
    bool m_file_counter_is_last_used;
    //! The flag indicates whether the next opened file will be the first file opened by this backend
    bool m_is_first_file;

    implementation(std::uintmax_t rotation_size, auto_newline_mode auto_newline, bool auto_flush, bool enable_final_rotation) :
        m_file_name_pattern_has_counter(false),
        m_file_counter(0u),
        m_file_open_mode(std::ios_base::trunc | std::ios_base::out),
        m_characters_written(0u),
        m_file_rotation_size(rotation_size),
        m_auto_newline_mode(auto_newline),
        m_auto_flush(auto_flush),
        m_final_rotation_enabled(enable_final_rotation),
        m_file_counter_is_last_used(false),
        m_is_first_file(true)
    {
    }
};

//! Constructor. No streams attached to the constructed backend, auto flush feature disabled.
BOOST_LOG_API text_file_backend::text_file_backend()
{
    construct(log::aux::empty_arg_list());
}

//! Destructor
BOOST_LOG_API text_file_backend::~text_file_backend()
{
    try
    {
        // Attempt to put the temporary file into storage
        if (m_impl->m_final_rotation_enabled && m_impl->m_file.is_open() && m_impl->m_characters_written > 0)
            rotate_file();
    }
    catch (...)
    {
    }

    delete m_impl;
}

//! Constructor implementation
BOOST_LOG_API void text_file_backend::construct(
    filesystem::path const& pattern,
    filesystem::path const& target_file_name,
    std::ios_base::openmode mode,
    std::uintmax_t rotation_size,
    time_based_rotation_predicate const& time_based_rotation,
    auto_newline_mode auto_newline,
    bool auto_flush,
    bool enable_final_rotation)
{
    m_impl = new implementation(rotation_size, auto_newline, auto_flush, enable_final_rotation);
    set_file_name_pattern_internal(pattern);
    set_target_file_name_pattern_internal(target_file_name);
    set_time_based_rotation(time_based_rotation);
    set_open_mode(mode);
}

//! The method sets maximum file size.
BOOST_LOG_API void text_file_backend::set_rotation_size(std::uintmax_t size)
{
    m_impl->m_file_rotation_size = size;
}

//! The method sets the maximum time interval between file rotations.
BOOST_LOG_API void text_file_backend::set_time_based_rotation(time_based_rotation_predicate const& predicate)
{
    m_impl->m_time_based_rotation = predicate;
}

//! The method allows to enable or disable log file rotation on sink destruction.
BOOST_LOG_API void text_file_backend::enable_final_rotation(bool enable)
{
    m_impl->m_final_rotation_enabled = enable;
}

//! Sets the flag to automatically flush write buffers of the file being written after each log record.
BOOST_LOG_API void text_file_backend::auto_flush(bool enable)
{
    m_impl->m_auto_flush = enable;
}

//! Selects whether a trailing newline should be automatically inserted after every log record.
BOOST_LOG_API void text_file_backend::set_auto_newline_mode(auto_newline_mode mode)
{
    m_impl->m_auto_newline_mode = mode;
}

//! The method writes the message to the sink
BOOST_LOG_API void text_file_backend::consume(record_view const& rec, string_type const& formatted_message)
{
    using traits_t = file_char_traits< string_type::value_type >;

    filesystem::path prev_file_name;
    bool use_prev_file_name = false;
    if (BOOST_UNLIKELY(!m_impl->m_file.good()))
    {
        // The file stream is not operational. One possible reason is that there is no more free space
        // on the file system. In this case it is possible that this log record will fail to be written as well,
        // leaving the newly created file empty. Eventually this results in lots of empty log files.
        // We should take precautions to avoid this. https://svn.boost.org/trac/boost/ticket/11016
        prev_file_name = m_impl->m_file_name;
        close_file();

        system::error_code ec;
        std::uintmax_t size = filesystem::file_size(prev_file_name, ec);
        if (!!ec || size == 0)
        {
            // To reuse the empty file avoid re-generating the new file name later
            use_prev_file_name = true;
        }
        else if (!!m_impl->m_file_collector)
        {
            // Complete file rotation
            m_impl->m_file_collector->store_file(prev_file_name);
        }
    }
    else if
    (
        m_impl->m_file.is_open() &&
        (
            (m_impl->m_characters_written > m_impl->m_file_rotation_size || (m_impl->m_file_rotation_size - m_impl->m_characters_written) < formatted_message.size()) ||
            (!m_impl->m_time_based_rotation.empty() && m_impl->m_time_based_rotation())
        )
    )
    {
        rotate_file();
    }

    for (const unsigned int last_file_counter = m_impl->m_file_counter - 1u; !m_impl->m_file.is_open();)
    {
        filesystem::path new_file_name;
        if (!use_prev_file_name)
        {
            unsigned int file_counter = m_impl->m_file_counter;
            if (BOOST_LIKELY(m_impl->m_file_counter_is_last_used))
            {
                // If the sink backend is configured to append to a previously written file and the file pattern
                // includes a file counter, don't increment the counter and try to open the existing file, with the last
                // used counter value. Only do this if the file is not moved to a different storage location by the file collector.
                bool increment_file_counter = true;
                if (BOOST_UNLIKELY(m_impl->m_is_first_file && (m_impl->m_file_open_mode & std::ios_base::app) != 0 && m_impl->m_file_name_pattern_has_counter))
                {
                    filesystem::path last_file_name = m_impl->m_storage_dir / m_impl->m_file_name_generator(file_counter);
                    if (!!m_impl->m_file_collector)
                    {
                        increment_file_counter = !m_impl->m_file_collector->is_in_storage(last_file_name);
                    }
                    else
                    {
                        system::error_code ec;
                        increment_file_counter = filesystem::status(last_file_name, ec).type() != filesystem::regular_file;
                    }
                }

                if (BOOST_LIKELY(increment_file_counter))
                {
                    ++file_counter;
                    m_impl->m_file_counter = file_counter;
                }
            }
            else
            {
                m_impl->m_file_counter_is_last_used = true;
            }

            new_file_name = m_impl->m_storage_dir / m_impl->m_file_name_generator(file_counter);
        }
        else
        {
            prev_file_name.swap(new_file_name);
            use_prev_file_name = false;
        }

        filesystem::create_directories(new_file_name.parent_path());

        m_impl->m_file.open(new_file_name, m_impl->m_file_open_mode);
        if (BOOST_UNLIKELY(!m_impl->m_file.is_open()))
        {
            BOOST_THROW_EXCEPTION(filesystem_error(
                "Failed to open file for writing",
                new_file_name,
                system::error_code(system::errc::io_error, system::generic_category())));
        }
        m_impl->m_file_name.swap(new_file_name);
        m_impl->m_is_first_file = false;

        // Check the file size before invoking the open handler, as it may write more data to the file.
        // Only do this check if the file counter is present in the file name and we haven't exhausted it to avoid looping indefinitely.
        m_impl->m_characters_written = static_cast< std::streamoff >(m_impl->m_file.tellp());
        if (m_impl->m_characters_written > 0 &&
            (m_impl->m_characters_written > m_impl->m_file_rotation_size || (m_impl->m_file_rotation_size - m_impl->m_characters_written) < formatted_message.size()) &&
            m_impl->m_file_name_pattern_has_counter && m_impl->m_file_counter != last_file_counter)
        {
            // Avoid running the close handler, as we haven't run the open handler yet
            struct close_handler_backup_guard
            {
                explicit close_handler_backup_guard(close_handler_type& orig_close_handler) noexcept :
                    m_orig_close_handler(orig_close_handler)
                {
                    orig_close_handler.swap(m_backup_close_handler);
                }
                ~close_handler_backup_guard() noexcept
                {
                    m_orig_close_handler.swap(m_backup_close_handler);
                }

            private:
                close_handler_type& m_orig_close_handler;
                close_handler_type m_backup_close_handler;
            }
            close_handler_guard(m_impl->m_close_handler);

            rotate_file();
            continue;
        }

        if (!m_impl->m_open_handler.empty())
        {
            m_impl->m_open_handler(m_impl->m_file);

            // Update the size of the written data, but don't rotate the file. If the open handler
            // exceeds the file size limit we could end up in an infinite loop, as we are constantly
            // rotating the file and immediately exceeding its size limit after the open handler is run.
            // Write the log record and then rotate the file upon the next log record.
            m_impl->m_characters_written = static_cast< std::streamoff >(m_impl->m_file.tellp());
        }

        break;
    }

    m_impl->m_file.write(formatted_message.data(), static_cast< std::streamsize >(formatted_message.size()));
    m_impl->m_characters_written += formatted_message.size();

    if (m_impl->m_auto_newline_mode != disabled_auto_newline)
    {
        if (m_impl->m_auto_newline_mode == always_insert || formatted_message.empty() || *formatted_message.rbegin() != traits_t::newline)
        {
            m_impl->m_file.put(traits_t::newline);
            ++m_impl->m_characters_written;
        }
    }

    if (m_impl->m_auto_flush)
        m_impl->m_file.flush();
}

//! The method flushes the currently open log file
BOOST_LOG_API void text_file_backend::flush()
{
    if (m_impl->m_file.is_open())
        m_impl->m_file.flush();
}

//! The method sets file name pattern
BOOST_LOG_API void text_file_backend::set_file_name_pattern_internal(filesystem::path const& pattern)
{
    using traits_t = file_char_traits< path_char_type >;

    parse_file_name_pattern
    (
        !pattern.empty() ? pattern : filesystem::path(traits_t::default_file_name_pattern()),
        m_impl->m_storage_dir,
        m_impl->m_file_name_pattern,
        m_impl->m_file_name_generator,
        m_impl->m_file_name_pattern_has_counter
    );
}

//! The method sets target file name pattern
BOOST_LOG_API void text_file_backend::set_target_file_name_pattern_internal(filesystem::path const& pattern)
{
    if (!pattern.empty())
    {
        bool has_file_counter = false;
        parse_file_name_pattern(pattern, m_impl->m_target_storage_dir, m_impl->m_target_file_name_pattern, m_impl->m_target_file_name_generator, has_file_counter);
    }
    else
    {
        m_impl->m_target_storage_dir.clear();
        m_impl->m_target_file_name_pattern.clear();
        m_impl->m_target_file_name_generator.clear();
    }
}

//! Closes the currently open file
void text_file_backend::close_file()
{
    if (m_impl->m_file.is_open())
    {
        if (!m_impl->m_close_handler.empty())
        {
            // Rationale: We should call the close handler even if the stream is !good() because
            // writing the footer may not be the only thing the handler does. However, there is
            // a chance that the file had become writable since the last failure (e.g. there was
            // no space left to write the last record, but it got freed since then), so if the handler
            // attempts to write a footer it may succeed now. For this reason we clear the stream state
            // and let the handler have a try.
            m_impl->m_file.clear();
            m_impl->m_close_handler(m_impl->m_file);
        }

        m_impl->m_file.close();
    }

    m_impl->m_file.clear();
    m_impl->m_characters_written = 0;
    m_impl->m_file_name.clear();
}

//! The method rotates the file
BOOST_LOG_API void text_file_backend::rotate_file()
{
    filesystem::path prev_file_name = m_impl->m_file_name;
    close_file();

    // Check if the file has been created in the first place
    system::error_code ec;
    filesystem::file_status status = filesystem::status(prev_file_name, ec);
    if (status.type() == filesystem::regular_file)
    {
        if (!!m_impl->m_target_file_name_generator)
        {
            filesystem::path new_file_name = m_impl->m_target_storage_dir / m_impl->m_target_file_name_generator(m_impl->m_file_counter);

            if (new_file_name != prev_file_name)
            {
                filesystem::create_directories(new_file_name.parent_path());
                move_file(prev_file_name, new_file_name);

                prev_file_name.swap(new_file_name);
            }
        }

        if (!!m_impl->m_file_collector)
            m_impl->m_file_collector->store_file(prev_file_name);
    }
}

//! The method sets the file open mode
BOOST_LOG_API void text_file_backend::set_open_mode(std::ios_base::openmode mode)
{
    mode |= std::ios_base::out;
    mode &= ~std::ios_base::in;
    if ((mode & std::ios_base::app) != 0)
        mode |= std::ios_base::ate; // we need to seek to end after opening the file to obtain its size
    else
        mode |= std::ios_base::trunc;
    m_impl->m_file_open_mode = mode;
}

//! The method sets file collector
BOOST_LOG_API void text_file_backend::set_file_collector(shared_ptr< file::collector > const& collector)
{
    m_impl->m_file_collector = collector;
}

//! The method sets file open handler
BOOST_LOG_API void text_file_backend::set_open_handler(open_handler_type const& handler)
{
    m_impl->m_open_handler = handler;
}

//! The method sets file close handler
BOOST_LOG_API void text_file_backend::set_close_handler(close_handler_type const& handler)
{
    m_impl->m_close_handler = handler;
}

//! The method returns name of the currently open log file. If no file is open, returns an empty path.
BOOST_LOG_API filesystem::path text_file_backend::get_current_file_name() const
{
    return m_impl->m_file_name;
}

//! Performs scanning of the target directory for log files
BOOST_LOG_API std::uintmax_t text_file_backend::scan_for_files(file::scan_method method, bool update_counter)
{
    if (BOOST_UNLIKELY(!m_impl->m_file_collector))
    {
        BOOST_LOG_THROW_DESCR(setup_error, "File collector is not set");
    }

    file::scan_result result = m_impl->m_file_collector->scan_for_files
    (
        method,
        m_impl->m_target_file_name_pattern.empty() ? m_impl->m_file_name_pattern : m_impl->m_target_file_name_pattern
    );

    if (update_counter && !!result.last_file_counter)
    {
        if (!m_impl->m_file_counter_is_last_used || (*result.last_file_counter - m_impl->m_file_counter) < ((~0u) ^ ((~0u) >> 1u)))
        {
            m_impl->m_file_counter = *result.last_file_counter;
            m_impl->m_file_counter_is_last_used = true;
        }
    }

    return result.found_count;
}

} // namespace sinks

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>
