/*
 * Copyright (c) 2026-present, the Ladybird developers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <AK/ScopeGuard.h>
#include <LibTest/TestCase.h>
#include <UI/Qt/StringUtils.h>
#include <UI/Qt/SystemAppearance.h>
#include <UI/Qt/TabBar.h>
#include <UI/Qt/Theme.h>

#include <QAbstractAnimation>
#include <QApplication>
#include <QCoreApplication>
#include <QImage>
#include <QMouseEvent>
#include <QPixmap>
#include <QWheelEvent>

static void populate_tab_bar(Ladybird::TabBar& bar, int tab_count)
{
    bar.setUsesScrollButtons(false);
    bar.setExpanding(false);
    bar.resize(400, 35);
    bar.set_available_width(bar.width());
    for (int index = 0; index < tab_count; ++index) {
        auto title = QString::number(index);
        bar.addTab(title);
        bar.setTabToolTip(index, title);
    }
    bar.show();
}

static String tab_at_position(Ladybird::TabBar const& bar, QPoint point)
{
    auto tooltip = bar.tooltip_at(point);
    return tooltip.has_value() ? ak_string_from_qstring(tooltip->text) : String {};
}

static void check_tab_title_fade(Ladybird::TabLayout layout, int width, int title_end, qreal scale)
{
    Ladybird::TabBar bar(nullptr);
    bar.set_tab_layout(layout);
    bar.setExpanding(false);
    bar.setUsesScrollButtons(false);
    bar.addTab(QStringLiteral("GitHub - LibWeb - A long page title"));
    bar.addTab(QString {});
    bar.setCurrentIndex(1);

    // Leave the unselected tab's background transparent so the pixels give us the glyphs' coverage directly.
    auto render = [&](int bar_width) {
        bar.resize(bar_width, 70);
        bar.set_available_width(bar_width);
        QImage image(bar.size() * scale, QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(scale);
        image.fill(Qt::transparent);
        bar.render(&image, {}, {}, {});
        return image;
    };

    // Keep the horizontal reference long enough to be left-aligned even at the wider size.
    auto reference = render(200);
    auto faded = render(width);
    // Keep the same leading icon position. An empty title would center the icon alone.
    bar.setTabText(0, QString(80, QChar::Nbsp));
    auto blank = render(width);
    auto title_start = qRound((layout == Ladybird::TabLayout::Horizontal ? 30 : 38) * scale);
    int differences = 0;
    bool has_solid_text = false;
    bool has_faded_text = false;
    for (int x = title_start; x < qRound(title_end * scale); ++x) {
        auto opacity = clamp((title_end * scale - x - 0.5) / (24 * scale), 0.0, 1.0);
        for (int y = 0; y < qRound(32 * scale); ++y) {
            auto actual = qAlpha(faded.pixel(x, y));
            auto expected = qRound(qAlpha(reference.pixel(x, y)) * opacity);
            if (abs(actual - expected) > 2)
                ++differences;
            if (opacity == 1)
                has_solid_text |= actual > 0;
            else
                has_faded_text |= actual > 0;
        }
    }
    if (differences)
        warnln("Tab bar width {} at scale {}: {} mismatched title pixels", width, scale, differences);
    EXPECT_EQ(differences, 0);
    EXPECT_EQ(has_solid_text, layout == Ladybird::TabLayout::Horizontal);
    EXPECT(has_faded_text);
    EXPECT(faded.copy(0, 0, title_start, faded.height()) == blank.copy(0, 0, title_start, blank.height()));
}

TEST_CASE(cut_tab_title_fades_without_splitting_glyphs)
{
    // Subpixel antialiasing gives text drawn into an image different coverage even at an integer device pixel ratio.
    auto font = QApplication::font();
    ScopeGuard restore_font = [font] { QApplication::setFont(font); };
    font.setStyleStrategy(QFont::NoSubpixelAntialias);
    QApplication::setFont(font);

    // The horizontal tab has 11px before the fade and the vertical one has just 19px in all.
    for (auto scale : { 1.0, 1.25, 1.5, 2.0 }) {
        check_tab_title_fade(Ladybird::TabLayout::Horizontal, 140, 65, scale);
        check_tab_title_fade(Ladybird::TabLayout::VerticalExpanded, 70, 57, scale);
    }
}

TEST_CASE(horizontal_tab_blocks_fill_the_strip)
{
    Ladybird::TabBar bar(nullptr);
    populate_tab_bar(bar, 4);
    for (auto width : { 1291, 640, 1001 }) {
        bar.resize(width, 30);
        bar.set_available_width(width);
        auto edge = 0;
        for (int i = 0; i < bar.count(); ++i) {
            auto block = bar.tabRect(i);
            EXPECT_EQ(block.left(), edge);
            EXPECT(block.width() == width / 4 || block.width() == width / 4 + 1);
            EXPECT_EQ(tab_at_position(bar, block.topLeft()), String::number(i));
            EXPECT_EQ(tab_at_position(bar, block.bottomRight()), String::number(i));
            edge = block.right() + 1;
        }
        EXPECT_EQ(edge, width);
    }
    bar.removeTab(2);
    EXPECT_EQ(bar.tabRect(2).right() + 1, bar.width());
    bar.removeTab(1);
    bar.removeTab(1);
    EXPECT_EQ(bar.tabRect(0).width(), bar.width());
}

TEST_CASE(horizontal_tab_blocks_have_square_corners_and_centered_content)
{
    Ladybird::TabBar bar(nullptr);
    bar.setExpanding(false);
    bar.setUsesScrollButtons(false);
    bar.resize(801, 30);
    bar.set_available_width(bar.width());
    bar.addTab("Selected");
    QPixmap icon(16, 16);
    icon.fill(Qt::red);
    bar.addTab(QIcon(icon), "Home");
    bar.set_tab_close_button(1, new Ladybird::TabBarButton({}, Ladybird::TabBarButton::Role::Close));
    bar.addTab("Third");

    QImage image(bar.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    bar.render(&image, {}, {}, {});
    auto const& chrome = Ladybird::Theme::chrome(bar);
    auto first = bar.tabRect(0);
    auto second = bar.tabRect(1);
    EXPECT(image.pixelColor(first.topLeft() + QPoint(1, 1)) == chrome.toolbar);
    EXPECT(image.pixelColor(first.bottomRight() - QPoint(2, 1)) == chrome.toolbar);
    for (auto y : { 0, 15, 29 }) {
        EXPECT(image.pixelColor(first.right(), y) == chrome.separator);
        EXPECT(image.pixelColor(second.right(), y) == chrome.separator);
    }

    // The inactive block is transparent, so its painted extent covers the favicon and title.
    QRect content;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = second.left(); x < second.right(); ++x) {
            if (qAlpha(image.pixel(x, y)) > 0)
                content |= QRect(x, y, 1, 1);
        }
    }
    EXPECT(content.width() > icon.width());
    EXPECT(abs(content.center().x() - second.center().x()) <= 2);
    EXPECT(abs(content.center().y() - second.center().y()) <= 1);
}

TEST_CASE(tab_close_button_stays_left_of_the_favicon_and_audio_button)
{
    Ladybird::TabBar bar(nullptr);
    populate_tab_bar(bar, 2);
    QPixmap icon(16, 16);
    icon.fill(Qt::red);
    bar.setTabIcon(1, QIcon(icon));
    auto* close = new Ladybird::TabBarButton({}, Ladybird::TabBarButton::Role::Close);
    auto* audio = new Ladybird::TabBarButton({}, Ladybird::TabBarButton::Role::Audio);
    bar.set_tab_close_button(1, close);
    bar.set_tab_audio_button(1, audio);
    bar.refresh_tab_layout();

    auto favicon_bounds = [&] {
        QImage image(bar.size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        bar.render(&image, {}, {}, {});
        QRect bounds;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (image.pixelColor(x, y) == Qt::red)
                    bounds |= QRect(x, y, 1, 1);
            }
        }
        return bounds;
    };
    auto check_controls = [&] {
        EXPECT(close->isVisible());
        EXPECT(audio->isVisible());
        EXPECT(bar.childAt(close->geometry().center()) == close);
        auto favicon = favicon_bounds();
        EXPECT(favicon.size() == icon.size());
        EXPECT(close->geometry().right() < favicon.left());
        EXPECT(favicon.right() < audio->geometry().left());
    };

    EXPECT(!close->isVisible());
    auto before_hover = favicon_bounds();
    auto position = bar.tabRect(1).center();
    QMouseEvent hover(QEvent::MouseMove, position, bar.mapToGlobal(position), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&bar, &hover);
    EXPECT(favicon_bounds() == before_hover);
    check_controls();

    // At minimum width, the full icon still fits between both controls.
    bar.resize(137, 30);
    bar.set_available_width(bar.width());
    EXPECT(bar.tabRect(1).contains(close->geometry()));
    check_controls();

    bar.resize(236, 70);
    bar.set_available_width(bar.width());
    bar.set_tab_layout(Ladybird::TabLayout::VerticalExpanded);
    check_controls();
}

TEST_CASE(horizontal_tabs_can_scroll_back_with_the_last_tab_selected)
{
    Ladybird::TabBar bar(nullptr);
    populate_tab_bar(bar, 28);

    auto last_tab_index = bar.count() - 1;
    auto last_tab_title = String::number(last_tab_index);
    QPoint near_right_edge { bar.width() - 20, bar.height() / 2 };
    EXPECT_NE(tab_at_position(bar, near_right_edge), last_tab_title);

    bar.setCurrentIndex(last_tab_index);
    EXPECT_EQ(tab_at_position(bar, near_right_edge), last_tab_title);

    QPoint near_left_edge { bar.tabRect(0).width() / 2, bar.height() / 2 };
    QPoint pixel_delta { 0, bar.width() / 3 };
    for (int step = 0; step < 2; ++step) {
        QWheelEvent wheel_event(near_left_edge, bar.mapToGlobal(near_left_edge), pixel_delta, {}, Qt::NoButton, Qt::NoModifier, Qt::ScrollUpdate, false);
        QCoreApplication::sendEvent(&bar, &wheel_event);
        EXPECT(wheel_event.isAccepted());
    }
    EXPECT_EQ(tab_at_position(bar, near_left_edge), "0"_string);
    EXPECT_EQ(bar.currentIndex(), last_tab_index);
}

TEST_CASE(minimum_width_preset_determines_whether_horizontal_tabs_fit_in_the_strip)
{
    Ladybird::TabBar bar(nullptr);
    populate_tab_bar(bar, 6);
    EXPECT(bar.tabRect(5).right() < bar.width());

    bar.set_horizontal_tab_min_width_preset(WebView::HorizontalTabMinWidthPreset::Medium);
    EXPECT_EQ(bar.tabRect(1).width(), 112);
    EXPECT(bar.tabRect(5).right() >= bar.width());

    bar.set_horizontal_tab_min_width_preset(WebView::HorizontalTabMinWidthPreset::Large);
    EXPECT_EQ(bar.tabRect(1).width(), 232);

    bar.setCurrentIndex(5);
    bar.set_horizontal_tab_min_width_preset(WebView::HorizontalTabMinWidthPreset::Small);
    EXPECT(bar.tabRect(5).right() < bar.width());
    EXPECT_EQ(tab_at_position(bar, { bar.width() - 20, bar.height() / 2 }), "5"_string);
}

TEST_CASE(horizontal_wheel_ticks_retarget_the_pending_destination)
{
    if (Ladybird::SystemAppearance::prefers_reduced_motion())
        return;

    Ladybird::TabBar bar(nullptr);
    populate_tab_bar(bar, 6);
    bar.set_horizontal_tab_min_width_preset(WebView::HorizontalTabMinWidthPreset::Medium);

    auto position = bar.tabRect(0).center();
    for (int angle_delta : { -120, -120, 120 }) {
        QWheelEvent wheel_event(position, bar.mapToGlobal(position), {}, { 0, angle_delta }, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(&bar, &wheel_event);
        EXPECT(wheel_event.isAccepted());
    }
    EXPECT_EQ(tab_at_position(bar, position), "0"_string);

    auto advance_animations_to = [&](int milliseconds) {
        for (auto* animation : bar.findChildren<QAbstractAnimation*>()) {
            if (animation->state() == QAbstractAnimation::Running)
                animation->setCurrentTime(milliseconds);
        }
    };
    advance_animations_to(100);
    EXPECT_EQ(tab_at_position(bar, { bar.tabRect(0).right(), position.y() }), "1"_string);
    EXPECT_EQ(tab_at_position(bar, position), "0"_string);
    advance_animations_to(400);
    EXPECT_EQ(tab_at_position(bar, position), "1"_string);
    EXPECT_EQ(bar.currentIndex(), 0);
}

TEST_CASE(pressing_a_tab_close_button_stops_wheel_scrolling)
{
    if (Ladybird::SystemAppearance::prefers_reduced_motion())
        return;

    Ladybird::TabBar bar(nullptr);
    populate_tab_bar(bar, 6);

    auto* close_button = new Ladybird::TabBarButton({}, Ladybird::TabBarButton::Role::Close);
    bar.set_tab_close_button(2, close_button);
    bar.set_horizontal_tab_min_width_preset(WebView::HorizontalTabMinWidthPreset::Medium);
    EXPECT(!close_button->isVisible());
    auto position = bar.tabRect(2).center();
    QMouseEvent hover(QEvent::MouseMove, position, bar.mapToGlobal(position), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&bar, &hover);
    EXPECT(close_button->isVisible());

    auto button_position = close_button->rect().center();
    auto global_position = close_button->mapToGlobal(button_position);
    QWheelEvent wheel_event(bar.mapFromGlobal(global_position), global_position, {}, { 0, -120 }, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(&bar, &wheel_event);
    EXPECT(wheel_event.isAccepted());

    QMouseEvent press(QEvent::MouseButtonPress, button_position, global_position, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(close_button, &press);
    EXPECT(close_button->isDown());
    for (auto* animation : bar.findChildren<QAbstractAnimation*>()) {
        if (animation->state() == QAbstractAnimation::Running)
            animation->setCurrentTime(400);
    }

    EXPECT(close_button->mapToGlobal(button_position) == global_position);
}
