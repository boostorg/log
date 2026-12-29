/*
 *             Copyright Andrey Semashev 2026.
 * Distributed under the Boost Software License, Version 1.0.
 *    (See accompanying file LICENSE_1_0.txt or copy at
 *          http://www.boost.org/LICENSE_1_0.txt)
 */
/*!
 * \file   attr_value_extraction.cpp
 * \author Andrey Semashev
 * \date   29.12.2026
 *
 * \brief  This header contains tests for the attribute value extraction API.
 */

#define BOOST_TEST_MODULE attr_value_extraction

#include <string>
#include <boost/mpl/vector.hpp>
#include <boost/test/unit_test.hpp>
#include <boost/log/attributes/attribute_value_impl.hpp>
#include <boost/log/attributes/value_extraction.hpp>
#include <boost/log/attributes/fallback_policy.hpp>
#include <boost/log/expressions/keyword.hpp>
#include "make_record.hpp"

namespace mpl = boost::mpl;
namespace logging = boost::log;
namespace attrs = logging::attributes;

BOOST_LOG_ATTRIBUTE_KEYWORD(test_attr1, "attr1", int)
BOOST_LOG_ATTRIBUTE_KEYWORD(test_attr2, "attr2", std::string)
BOOST_LOG_ATTRIBUTE_KEYWORD(test_attr3, "attr3", int)
BOOST_LOG_ATTRIBUTE_KEYWORD(test_missing, "missing", int)

namespace {

using value_types = mpl::vector< int, double, std::string >;
using other_types = mpl::vector< std::string, double >;

const logging::attribute_name attr1("attr1");
const logging::attribute_name attr2("attr2");
const logging::attribute_name attr3("attr3");
const logging::attribute_name attr4("attr4");

logging::attribute_value make_int_value(int value)
{
    return attrs::make_attribute_value(value);
}

logging::attribute_value make_string_value(std::string const& value)
{
    return attrs::make_attribute_value(value);
}

void add_test_values(logging::attribute_value_set& values)
{
    values.insert(attr1, make_int_value(42));
    values.insert(attr2, make_string_value("hello"));
    values.insert(attr3, attrs::make_attribute_value< double >(5.5));
}

logging::record make_test_record()
{
    logging::record rec = make_record();
    if (!!rec)
        add_test_values(rec.attribute_values());
    return rec;
}

struct default_applier
{
    explicit default_applier(int& value) : m_value(value) {}

    void operator() (int const& value) const
    {
        m_value = value;
    }

    int& m_value;
};

} // namespace

// The test verifies extraction from a single attribute value.
BOOST_AUTO_TEST_CASE(attribute_value_extract)
{
    logging::attribute_value int_value = make_int_value(42);
    logging::attribute_value string_value = make_string_value("hello");
    logging::attribute_value empty;

    logging::value_ref< int > int_ref = int_value.extract< int >();
    BOOST_REQUIRE(!!int_ref);
    BOOST_CHECK_EQUAL(int_ref.get(), 42);
    BOOST_CHECK(!int_value.extract< double >());
    BOOST_CHECK(!empty.extract< int >());

    logging::value_ref< value_types > types_ref = int_value.extract< value_types >();
    BOOST_REQUIRE(!!types_ref);
    BOOST_CHECK_EQUAL(types_ref.get< int >(), 42);
    BOOST_CHECK(types_ref.get_ptr< double >() == nullptr);

    types_ref = string_value.extract< value_types >();
    BOOST_REQUIRE(!!types_ref);
    BOOST_CHECK_EQUAL(types_ref.get< std::string >(), "hello");

    BOOST_CHECK(!int_value.extract< other_types >());
    BOOST_CHECK(!empty.extract< value_types >());
}

// The test verifies extraction that throws when no value can be extracted.
BOOST_AUTO_TEST_CASE(attribute_value_extract_or_throw)
{
    logging::attribute_value int_value = make_int_value(42);
    logging::attribute_value string_value = make_string_value("hello");
    logging::attribute_value empty;

    int const& int_ref = int_value.extract_or_throw< int >();
    BOOST_CHECK_EQUAL(int_ref, 42);
    BOOST_CHECK_EQUAL(string_value.extract_or_throw< std::string >(), "hello");

    logging::value_ref< value_types > types_ref = string_value.extract_or_throw< value_types >();
    BOOST_REQUIRE(!!types_ref);
    BOOST_CHECK_EQUAL(types_ref.get< std::string >(), "hello");

    BOOST_CHECK_THROW(int_value.extract_or_throw< double >(), logging::invalid_type);
    BOOST_CHECK_THROW(int_value.extract_or_throw< other_types >(), logging::invalid_type);
    BOOST_CHECK_THROW(empty.extract_or_throw< int >(), logging::missing_value);
    BOOST_CHECK_THROW(empty.extract_or_throw< value_types >(), logging::missing_value);
}

// The test verifies all forms of attribute_value::extract_or_default.
BOOST_AUTO_TEST_CASE(attribute_value_extract_or_default)
{
    logging::attribute_value int_value = make_int_value(42);
    logging::attribute_value long_value = attrs::make_attribute_value< long >(42L);
    logging::attribute_value string_value = make_string_value("hello");
    logging::attribute_value empty;
    int default_value = 7;

    // T is deduced from the default value.
    int const& deduced = empty.extract_or_default(default_value);
    BOOST_CHECK_EQUAL(deduced, 7);
    BOOST_CHECK_EQUAL(int_value.extract_or_default(default_value), 42);
    BOOST_CHECK_EQUAL(string_value.extract_or_default(default_value), 7);

    // T is explicitly specified and is the same as DefaultT.
    int const& same_type = empty.extract_or_default< int >(default_value);
    BOOST_CHECK_EQUAL(same_type, 7);
    BOOST_CHECK_EQUAL(int_value.extract_or_default< int >(default_value), 42);

    // T is explicitly specified and differs from DefaultT. long is
    // constructible from int, and the result can refer to either type.
    using different_types = typename logging::result_of::extract_or_default< long, int >::extracted_type;
    logging::value_ref< different_types > different = empty.extract_or_default< long >(default_value);
    BOOST_REQUIRE(!!different);
    BOOST_CHECK_EQUAL(different.get< int >(), 7);
    BOOST_CHECK(different.get_ptr< long >() == nullptr);

    logging::value_ref< different_types > different_actual = long_value.extract_or_default< long >(default_value);
    BOOST_REQUIRE(!!different_actual);
    BOOST_CHECK_EQUAL(different_actual.get< long >(), 42L);
}

// The test verifies the free extract function for all source types.
BOOST_AUTO_TEST_CASE(free_extract)
{
    logging::attribute_value int_value = make_int_value(42);
    logging::attribute_value empty;
    logging::record rec = make_test_record();
    BOOST_REQUIRE(!!rec);
    logging::attribute_value_set const& values = rec.attribute_values();

    BOOST_CHECK(logging::extract< int >(int_value) == 42);
    BOOST_CHECK(!logging::extract< double >(int_value));
    BOOST_CHECK(!logging::extract< int >(empty));

    BOOST_CHECK(logging::extract< int >(attr1, values) == 42);
    BOOST_CHECK(!logging::extract< int >(attr4, values));
    BOOST_CHECK(!logging::extract< int >(attr2, values));

    BOOST_CHECK(logging::extract< int >(attr1, rec) == 42);
    BOOST_CHECK(!logging::extract< int >(attr4, rec));

    BOOST_CHECK(logging::extract(test_attr1, values) == 42);
    BOOST_CHECK(logging::extract(test_attr2, values) == "hello");
    BOOST_CHECK(!logging::extract(test_missing, values));
    BOOST_CHECK(!logging::extract(test_attr3, values));

    BOOST_CHECK(logging::extract(test_attr1, rec) == 42);
    BOOST_CHECK(!logging::extract(test_missing, rec));

    logging::record_view view = rec.lock();
    BOOST_REQUIRE(!!view);
    BOOST_CHECK(logging::extract< int >(attr1, view) == 42);
    BOOST_CHECK(!logging::extract< int >(attr4, view));
    BOOST_CHECK(logging::extract(test_attr1, view) == 42);
    BOOST_CHECK(!logging::extract(test_missing, view));
}

// The test verifies the free extract_or_throw function for all source types.
BOOST_AUTO_TEST_CASE(free_extract_or_throw)
{
    logging::attribute_value int_value = make_int_value(42);
    logging::attribute_value empty;
    logging::record rec = make_test_record();
    BOOST_REQUIRE(!!rec);
    logging::attribute_value_set const& values = rec.attribute_values();

    BOOST_CHECK_EQUAL(logging::extract_or_throw< int >(int_value), 42);
    BOOST_CHECK_THROW(logging::extract_or_throw< double >(int_value), logging::invalid_type);
    BOOST_CHECK_THROW(logging::extract_or_throw< int >(empty), logging::missing_value);

    BOOST_CHECK_EQUAL(logging::extract_or_throw< int >(attr1, values), 42);
    BOOST_CHECK_THROW(logging::extract_or_throw< int >(attr4, values), logging::missing_value);
    BOOST_CHECK_THROW(logging::extract_or_throw< int >(attr2, values), logging::invalid_type);

    BOOST_CHECK_EQUAL(logging::extract_or_throw< int >(attr1, rec), 42);
    BOOST_CHECK_THROW(logging::extract_or_throw< int >(attr4, rec), logging::missing_value);

    BOOST_CHECK_EQUAL(logging::extract_or_throw(test_attr1, values), 42);
    BOOST_CHECK_EQUAL(logging::extract_or_throw(test_attr2, values), "hello");
    BOOST_CHECK_THROW(logging::extract_or_throw(test_missing, values), logging::missing_value);
    BOOST_CHECK_THROW(logging::extract_or_throw(test_attr3, values), logging::invalid_type);

    BOOST_CHECK_EQUAL(logging::extract_or_throw(test_attr1, rec), 42);
    BOOST_CHECK_THROW(logging::extract_or_throw(test_missing, rec), logging::missing_value);

    logging::record_view view = rec.lock();
    BOOST_REQUIRE(!!view);
    BOOST_CHECK_EQUAL(logging::extract_or_throw< int >(attr1, view), 42);
    BOOST_CHECK_THROW(logging::extract_or_throw< int >(attr4, view), logging::missing_value);
    BOOST_CHECK_EQUAL(logging::extract_or_throw(test_attr1, view), 42);
    BOOST_CHECK_THROW(logging::extract_or_throw(test_missing, view), logging::missing_value);
}

// The test verifies the free extract_or_default function for all source types.
BOOST_AUTO_TEST_CASE(free_extract_or_default)
{
    logging::attribute_value int_value = make_int_value(42);
    logging::attribute_value empty;
    int default_value = 7;
    logging::record rec = make_test_record();
    BOOST_REQUIRE(!!rec);
    logging::attribute_value_set const& values = rec.attribute_values();

    BOOST_CHECK_EQUAL(logging::extract_or_default< int >(int_value, default_value), 42);
    BOOST_CHECK_EQUAL(logging::extract_or_default< int >(empty, default_value), 7);

    BOOST_CHECK_EQUAL(logging::extract_or_default< int >(attr1, values, default_value), 42);
    BOOST_CHECK_EQUAL(logging::extract_or_default< int >(attr4, values, default_value), 7);
    BOOST_CHECK_EQUAL(logging::extract_or_default< int >(attr2, values, default_value), 7);

    BOOST_CHECK_EQUAL(logging::extract_or_default< int >(attr1, rec, default_value), 42);
    BOOST_CHECK_EQUAL(logging::extract_or_default< int >(attr4, rec, default_value), 7);

    // The keyword supplies the value type, while DefaultT is deduced.
    BOOST_CHECK_EQUAL(logging::extract_or_default(test_attr1, values, default_value), 42);
    BOOST_CHECK_EQUAL(logging::extract_or_default(test_missing, values, default_value), 7);
    BOOST_CHECK_EQUAL(logging::extract_or_default(test_attr3, values, default_value), 7);

    BOOST_CHECK_EQUAL(logging::extract_or_default(test_attr1, rec, default_value), 42);
    BOOST_CHECK_EQUAL(logging::extract_or_default(test_missing, rec, default_value), 7);

    logging::record_view view = rec.lock();
    BOOST_REQUIRE(!!view);
    BOOST_CHECK_EQUAL(logging::extract_or_default< int >(attr1, view, default_value), 42);
    BOOST_CHECK_EQUAL(logging::extract_or_default< int >(attr4, view, default_value), 7);
    BOOST_CHECK_EQUAL(logging::extract_or_default(test_attr1, view, default_value), 42);
    BOOST_CHECK_EQUAL(logging::extract_or_default(test_missing, view, default_value), 7);

    // Explicitly different value and default types are also supported.
    using different_types = typename logging::result_of::extract_or_default< long, int >::extracted_type;
    logging::value_ref< different_types > different = logging::extract_or_default< long >(attr4, view, default_value);
    BOOST_REQUIRE(!!different);
    BOOST_CHECK_EQUAL(different.get< int >(), 7);
}

// The test verifies value_extractor with the fallback_to_none policy,
// including its overloads for attribute sets, records and record views.
BOOST_AUTO_TEST_CASE(value_extractor_fallback_to_none)
{
    logging::value_extractor< int, logging::fallback_to_none > extractor;
    logging::attribute_value int_value = make_int_value(42);
    logging::attribute_value empty;
    logging::record rec = make_test_record();
    BOOST_REQUIRE(!!rec);
    logging::attribute_value_set const& values = rec.attribute_values();

    BOOST_CHECK(extractor(int_value) == 42);
    BOOST_CHECK(!extractor(empty));
    BOOST_CHECK(!extractor(make_string_value("hello")));

    BOOST_CHECK(extractor(attr1, values) == 42);
    BOOST_CHECK(!extractor(attr4, values));
    BOOST_CHECK(!extractor(attr2, values));
    BOOST_CHECK(extractor(attr1, rec) == 42);
    BOOST_CHECK(!extractor(attr4, rec));

    logging::record_view view = rec.lock();
    BOOST_REQUIRE(!!view);
    BOOST_CHECK(extractor(attr1, view) == 42);
    BOOST_CHECK(!extractor(attr4, view));

    logging::value_extractor< int, logging::fallback_to_none > copy(extractor);
    BOOST_CHECK(copy(int_value) == 42);
}

// The test verifies value_extractor with the fallback_to_throw policy.
BOOST_AUTO_TEST_CASE(value_extractor_fallback_to_throw)
{
    logging::value_extractor< int, logging::fallback_to_throw > extractor;
    logging::attribute_value int_value = make_int_value(42);
    logging::attribute_value empty;

    BOOST_CHECK(extractor(int_value) == 42);
    BOOST_CHECK_THROW(extractor(empty), logging::missing_value);
    BOOST_CHECK_THROW(extractor(make_string_value("hello")), logging::invalid_type);
}

// The test verifies value_extractor with the fallback_to_default policy,
// including construction, copying and access to the fallback policy.
BOOST_AUTO_TEST_CASE(value_extractor_fallback_to_default)
{
    using extractor_type = logging::value_extractor< int, logging::fallback_to_default< int const& > >;
    int default_value = 7;
    extractor_type extractor(default_value);
    extractor_type copy(extractor);
    logging::attribute_value int_value = make_int_value(42);
    logging::attribute_value empty;

    BOOST_CHECK(extractor(int_value) == 42);
    BOOST_CHECK(extractor(empty) == 7);
    BOOST_CHECK(extractor(make_string_value("hello")) == 7);
    BOOST_CHECK(copy(empty) == 7);

    int policy_value = 0;
    default_applier applier(policy_value);
    BOOST_CHECK(extractor.get_fallback_policy().apply_default(applier));
    BOOST_CHECK_EQUAL(policy_value, 7);

    logging::value_extractor< int, logging::fallback_to_default< int > > default_constructed;
    BOOST_CHECK(default_constructed(empty) == 0);
}
