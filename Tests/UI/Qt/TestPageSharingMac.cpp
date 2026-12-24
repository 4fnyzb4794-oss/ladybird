/*
 * Copyright (c) 2026-present, the Ladybird developers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <LibTest/TestCase.h>
#include <LibURL/Parser.h>
#include <UI/Qt/PageSharingMac.h>

#include <QCoreApplication>
#include <QToolButton>

TEST_CASE(page_sharing_offers_web_links_only)
{
    QWidget window;
    Ladybird::PageSharingButtons buttons(window);
    auto* share = buttons.findChild<QToolButton*>("LadybirdShareButton");
    auto* air_drop = buttons.findChild<QToolButton*>("LadybirdAirDropButton");
    VERIFY(share && air_drop);
    EXPECT(!share->isEnabled());
    EXPECT(!air_drop->isEnabled());

    for (auto page : { "https://example.test/a%20page?q=test#part"sv, "http://example.test/"sv }) {
        buttons.set_page_url(URL::Parser::basic_parse(page).release_value());
        EXPECT(share->isEnabled());
        EXPECT(air_drop->isEnabled());
        EXPECT(!buttons.is_picker_open());
    }

    for (auto page : { "about:blank"sv, "about:settings"sv, "file:///private/document.pdf"sv, "data:text/plain,example"sv, "https://user:password@example.test/"sv }) {
        buttons.set_page_url(URL::Parser::basic_parse(page).release_value());
        EXPECT(!share->isEnabled());
        EXPECT(!air_drop->isEnabled());
    }
}

TEST_CASE(page_sharing_buttons_fit_the_tab_strip_and_collapsed_sidebar)
{
    QWidget window;
    Ladybird::PageSharingButtons buttons(window);
    window.show();
    auto* share = buttons.findChild<QToolButton*>("LadybirdShareButton");
    auto* air_drop = buttons.findChild<QToolButton*>("LadybirdAirDropButton");
    VERIFY(share && air_drop);

    for (auto vertical : { false, true, false }) {
        buttons.set_vertical(vertical);
        buttons.resize(buttons.sizeHint());
        QCoreApplication::processEvents();
        EXPECT(buttons.rect().contains(share->geometry()));
        EXPECT(buttons.rect().contains(air_drop->geometry()));
        EXPECT(!share->geometry().intersects(air_drop->geometry()));
        if (vertical)
            EXPECT(share->geometry().bottom() < air_drop->y());
        else
            EXPECT(share->geometry().right() < air_drop->x());
    }
}
