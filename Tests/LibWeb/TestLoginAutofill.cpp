/*
 * Copyright (c) 2026-present, the Ladybird developers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include "FetchTestDocument.h"
#include <LibTest/TestCase.h>
#include <LibURL/Parser.h>
#include <LibWeb/HTML/AttributeNames.h>
#include <LibWeb/HTML/HTMLInputElement.h>

using Web::HTML::HTMLInputElement;
namespace AttributeNames = Web::HTML::AttributeNames;

static GC::Ref<Web::DOM::Document> login_document(Utf16String const& html)
{
    install_font_plugin();
    auto document = create_test_document();
    auto url = URL::Parser::basic_parse("https://example.test/login"sv).release_value();
    document->set_url(url);
    document->set_origin(url.origin());
    document->set_initial_visibility_state(Web::HTML::VisibilityState::Visible);
    if (!document->body())
        document->populate_with_html_head_and_body();
    VERIFY(document->body()->set_inner_html(html));
    document->update_style();
    return document;
}

TEST_CASE(filling_a_login_only_changes_the_chosen_form)
{
    auto document = login_document(R"(<form><input id=other></form>
        <form action="/session">
            <input id=extra><input id=user type=email autocomplete="section-login username">
            <input id=pass type=password autocomplete=current-password>
        </form>)"_utf16);
    auto& password = as<HTMLInputElement>(*document->get_element_by_id("pass"_utf16));
    EXPECT(password.can_fill_login());
    password.fill_login("me@example.test"_utf16, "test-value"_utf16);
    EXPECT_EQ(password.value(), "test-value"_utf16);
    EXPECT_EQ(as<HTMLInputElement>(*document->get_element_by_id("user"_utf16)).value(), "me@example.test"_utf16);
    EXPECT(as<HTMLInputElement>(*document->get_element_by_id("other"_utf16)).value().is_empty());
    EXPECT(as<HTMLInputElement>(*document->get_element_by_id("extra"_utf16)).value().is_empty());
}

TEST_CASE(filling_a_login_rechecks_the_field_and_form_after_account_selection)
{
    auto document = login_document("<form id=login><input id=pass type=password></form><button id=submit form=login></button>"_utf16);
    auto& password = as<HTMLInputElement>(*document->get_element_by_id("pass"_utf16));
    auto& form = *document->get_element_by_id("login"_utf16);
    EXPECT(password.can_fill_login());
    auto expect_no_fill = [&] {
        EXPECT(!password.can_fill_login());
        password.fill_login("user"_utf16, "test-value"_utf16);
        EXPECT(password.value().is_empty());
    };

    password.set_attribute_value(AttributeNames::type, "text"_utf16);
    expect_no_fill();
    password.set_attribute_value(AttributeNames::type, "password"_utf16);
    password.set_attribute_value(AttributeNames::readonly, ""_utf16);
    expect_no_fill();
    password.remove_attribute(AttributeNames::readonly);
    password.set_attribute_value(AttributeNames::autocomplete, "section-test NEW-password"_utf16);
    expect_no_fill();
    password.remove_attribute(AttributeNames::autocomplete);
    form.set_attribute_value(AttributeNames::action, "https://example.test:8443/login"_utf16);
    expect_no_fill();
    form.set_attribute_value(AttributeNames::action, "https://other.example.test/"_utf16);
    expect_no_fill();
    form.remove_attribute(AttributeNames::action);
    auto& submit = *document->get_element_by_id("submit"_utf16);
    submit.set_attribute_value(AttributeNames::formaction, "http://example.test/"_utf16);
    expect_no_fill();
    submit.remove_attribute(AttributeNames::formaction);
    EXPECT(password.can_fill_login());
    document->set_origin(URL::Origin::create_opaque());
    expect_no_fill();
    auto url = URL::Parser::basic_parse("http://example.test/"sv).release_value();
    document->set_url(url);
    document->set_origin(url.origin());
    expect_no_fill();
}
