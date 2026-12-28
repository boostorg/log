/*
 *          Copyright Andrey Semashev 2007 - 2015.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   text_multifile_backend.cpp
 * \author Andrey Semashev
 * \date   09.06.2009
 *
 * \brief  This header is the Boost.Log library implementation, see the library documentation
 *         at http://www.boost.org/doc/libs/release/libs/log/doc/html/index.html.
 */

#include <boost/log/detail/config.hpp>
#include <ios>
#include <boost/filesystem/path.hpp>
#include <boost/filesystem/fstream.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/log/detail/parameter_tools.hpp>
#include <boost/log/sinks/auto_newline_mode.hpp>
#include <boost/log/sinks/text_multifile_backend.hpp>
#include <boost/log/detail/header.hpp>

namespace boost {

BOOST_LOG_OPEN_NAMESPACE

namespace sinks {

//! Sink implementation data
struct text_multifile_backend::implementation
{
    //! File name composer
    file_name_composer_type m_file_name_composer;
    //! Base path for absolute path composition
    const filesystem::path m_base_path;
    //! File stream
    filesystem::ofstream m_file;
    //! Indicates whether to append a trailing newline after every log record
    auto_newline_mode m_auto_newline_mode;

    explicit implementation(auto_newline_mode auto_newline) :
        m_base_path(filesystem::current_path()),
        m_auto_newline_mode(auto_newline)
    {
    }

    //! Makes relative path absolute with respect to the base path
    filesystem::path make_absolute(filesystem::path const& p)
    {
        return filesystem::absolute(p, m_base_path);
    }
};

//! Default constructor
BOOST_LOG_API text_multifile_backend::text_multifile_backend()
{
    construct(log::aux::empty_arg_list());
}

//! Constructor implementation
BOOST_LOG_API void text_multifile_backend::construct(auto_newline_mode auto_newline)
{
    m_impl = new implementation(auto_newline);
}

//! Destructor
BOOST_LOG_API text_multifile_backend::~text_multifile_backend()
{
    delete m_impl;
}

//! The method sets the file name composer
BOOST_LOG_API void text_multifile_backend::set_file_name_composer_internal(file_name_composer_type const& composer)
{
    m_impl->m_file_name_composer = composer;
}

//! Selects whether a trailing newline should be automatically inserted after every log record.
BOOST_LOG_API void text_multifile_backend::set_auto_newline_mode(auto_newline_mode mode)
{
    m_impl->m_auto_newline_mode = mode;
}

//! The method writes the message to the sink
BOOST_LOG_API void text_multifile_backend::consume(record_view const& rec, string_type const& formatted_message)
{
    if (BOOST_LIKELY(!m_impl->m_file_name_composer.empty()))
    {
        filesystem::path file_name = m_impl->make_absolute(m_impl->m_file_name_composer(rec));
        filesystem::create_directories(file_name.parent_path());
        m_impl->m_file.open(file_name, std::ios_base::out | std::ios_base::app);
        if (BOOST_LIKELY(m_impl->m_file.is_open()))
        {
            m_impl->m_file.write(formatted_message.data(), static_cast< std::streamsize >(formatted_message.size()));
            if (m_impl->m_auto_newline_mode != disabled_auto_newline)
            {
                if (m_impl->m_auto_newline_mode == always_insert || formatted_message.empty() || *formatted_message.rbegin() != static_cast< string_type::value_type >('\n'))
                    m_impl->m_file.put(static_cast< string_type::value_type >('\n'));
            }
            m_impl->m_file.close();
        }
    }
}

} // namespace sinks

BOOST_LOG_CLOSE_NAMESPACE // namespace log

} // namespace boost

#include <boost/log/detail/footer.hpp>
