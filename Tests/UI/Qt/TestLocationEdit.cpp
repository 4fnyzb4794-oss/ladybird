/*
 * Copyright (c) 2026-present, the Ladybird developers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <AK/JsonObject.h>
#include <LibTest/TestCase.h>
#include <LibURL/Parser.h>
#include <UI/Qt/LocationEdit.h>

#include <QAction>
#include <QClipboard>
#include <QCoreApplication>
#include <QFocusEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QListView>
#include <QMenu>
#include <QMouseEvent>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

namespace {

class TestSuggestionProvider final : public WebView::OmniboxSuggestionProvider {
public:
    AK_ALLOC_WITH_KMALLOC;

    virtual void query(WebView::AutocompleteQueryID query_id, String, size_t) override
    {
        Vector<WebView::AutocompleteSuggestion> suggestions;
        for (auto const& text : suggestion_texts) {
            WebView::AutocompleteSuggestion suggestion;
            suggestion.text = text;
            suggestions.append(move(suggestion));
        }
        on_suggestions(query_id, move(suggestions), WebView::AutocompleteResultKind::Final);
    }

    virtual void cancel() override { }

    Vector<String> suggestion_texts;
};

class FixedSuggestionProvider final : public WebView::OmniboxSuggestionProvider {
public:
    AK_ALLOC_WITH_KMALLOC;

    explicit FixedSuggestionProvider(Vector<WebView::AutocompleteSuggestion> suggestions)
        : m_suggestions(move(suggestions))
    {
    }

    virtual void query(WebView::AutocompleteQueryID query_id, String, size_t) override
    {
        on_suggestions(query_id, m_suggestions, WebView::AutocompleteResultKind::Final);
    }

    virtual void cancel() override { }

private:
    Vector<WebView::AutocompleteSuggestion> m_suggestions;
};

WebView::AutocompleteSuggestion suggestion(WebView::AutocompleteSuggestionSource source, StringView text)
{
    return {
        .source = source,
        .text = MUST(String::from_utf8(text)),
        .title = {},
        .subtitle = {},
        .favicon_png = {},
        .highlight_input = {},
        .can_be_automatically_selected = true,
        .can_be_inline_completed = source == WebView::AutocompleteSuggestionSource::History,
    };
}

void commit_text(Ladybird::LocationEdit& field, QString const& text)
{
    QInputMethodEvent event;
    event.setCommitString(text);
    QCoreApplication::sendEvent(&field, &event);
}

}

TEST_CASE(switching_search_engines_repeats_the_query_without_changing_the_default)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    settings.set_search_engine_settings({ .engine = settings.find_search_engine_by_name("DuckDuckGo"sv), .suggestions = true });
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<TestSuggestionProvider>());
    field.resize(560, 28);
    window.show();
    window.activateWindow();
    QCoreApplication::processEvents();
    field.clearFocus();

    auto* button = field.findChild<QToolButton*>("LadybirdLocationSearchSwitch");
    VERIFY(button);
    auto original_margin = field.textMargins().right();
    Vector<String> destinations;
    field.on_navigation = [&](String input, Optional<URL::URL> url, WebView::OmniboxDestinationKind kind) {
        VERIFY(url.has_value());
        EXPECT_EQ(input, url->serialize());
        EXPECT_EQ(kind, WebView::OmniboxDestinationKind::URL);
        destinations.append(url->serialize());
    };
    field.set_url(URL::Parser::basic_parse("https://duckduckgo.com/?t=browser&q=C%2B%2B+caf%C3%A9+%26+tea&ia=web"sv));
    EXPECT(button->isVisible());
    EXPECT(button->text() == "Google");
    EXPECT(field.textMargins().right() > original_margin);
    EXPECT(destinations.is_empty());
    settings.set_appearance({ .show_domain_only = true });
    EXPECT(field.text() == QStringLiteral("duckduckgo.com"));
    button->click();
    EXPECT_EQ(destinations.size(), 1u);
    EXPECT_EQ(destinations.last(), "https://www.google.com/search?q=C%2B%2B%20caf%C3%A9%20%26%20tea"sv);
    EXPECT(button->text() == "DuckDuckGo");
    button->click();
    EXPECT_EQ(destinations.size(), 2u);
    EXPECT_EQ(destinations.last(), "https://duckduckgo.com/?q=C%2B%2B%20caf%C3%A9%20%26%20tea"sv);
    EXPECT_EQ(settings.search_engine_settings().engine->name, "DuckDuckGo"sv);
    EXPECT(settings.search_engine_settings().suggestions);

    field.setFocus();
    EXPECT(button->isHidden());
    field.clearFocus();
    EXPECT(button->isVisible());
    field.set_url_is_hidden(true);
    EXPECT(button->isHidden());
    field.set_url_is_hidden(false);
    field.set_url(URL::Parser::basic_parse("https://example.com/?q=not-a-search"sv));
    EXPECT(button->isHidden());
    EXPECT_EQ(field.textMargins().right(), original_margin);
}

TEST_CASE(search_switch_menu_uses_configured_engines_and_keeps_url_like_terms_as_searches)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<TestSuggestionProvider>());
    field.resize(220, 28);
    window.show();
    QCoreApplication::processEvents();
    field.clearFocus();
    field.set_url(URL::Parser::basic_parse("https://duckduckgo.com/?q=setup.py"sv));
    auto* button = field.findChild<QToolButton*>("LadybirdLocationSearchSwitch");
    VERIFY(button && button->isVisible());
    EXPECT_EQ(button->popupMode(), QToolButton::InstantPopup);
    settings.add_custom_search_engine({ "Example"_string, "https://example.test/find?term=%s"_string });
    auto* menu = button->menu();
    VERIFY(menu);
    menu->popup(button->mapToGlobal(button->rect().bottomLeft()));
    QAction* custom = nullptr;
    for (auto* action : menu->actions()) {
        EXPECT(action->text() != "DuckDuckGo");
        if (action->text() == "Example")
            custom = action;
    }
    VERIFY(custom);
    menu->close();
    custom->trigger();
    EXPECT_EQ(field.url()->serialize(), "https://example.test/find?term=setup.py"sv);
    EXPECT(button->isVisible());
    settings.remove_custom_search_engine(settings.find_search_engine_by_name("Example"sv).value());
    EXPECT(button->isHidden());
}

TEST_CASE(zoom_indicator_hides_while_editing_or_when_the_url_is_hidden)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<TestSuggestionProvider>());
    window.show();
    window.activateWindow();
    QCoreApplication::processEvents();
    field.clearFocus();
    auto* zoom = new QAction("110%", &field);
    field.set_zoom_action(zoom);
    auto* zoom_button = field.findChild<QToolButton*>("LadybirdLocationZoomIndicator");
    VERIFY(zoom_button);
    EXPECT(zoom_button->isVisible());

    field.setFocus();
    EXPECT(field.hasFocus());
    EXPECT(zoom_button->isHidden());
    zoom->setText("120%");
    EXPECT(zoom_button->isHidden());

    field.clearFocus();
    EXPECT(zoom_button->isVisible());
    EXPECT(zoom_button->text() == QStringLiteral("120%"));

    field.set_url_is_hidden(true);
    EXPECT(!field.is_editing_location());
    EXPECT(zoom_button->isHidden());
    zoom->setText("130%");
    EXPECT(zoom_button->isHidden());

    field.set_url_is_hidden(false);
    EXPECT(zoom_button->isVisible());
    EXPECT(zoom_button->text() == QStringLiteral("130%"));
}

#ifdef AK_OS_MACOS
TEST_CASE(control_n_and_p_navigate_location_suggestions)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget host;
    QVBoxLayout layout(&host);
    auto provider = make<TestSuggestionProvider>();
    provider->suggestion_texts = { "asdf"_string, "asdf one"_string, "asdf two"_string };
    Ladybird::LocationEdit field(&host, settings, move(provider));
    field.set_suggestions_host(&host);
    auto* list = host.findChild<QListView*>();
    VERIFY(list);
    QFocusEvent focus { QEvent::FocusIn };
    QCoreApplication::sendEvent(&field, &focus);

    auto press = [&](Qt::Key key, Qt::KeyboardModifiers modifiers) {
        QKeyEvent event { QEvent::KeyPress, key, modifiers };
        QCoreApplication::sendEvent(&field, &event);
    };

    field.setText("text");
    field.setCursorPosition(2);
    press(Qt::Key_N, Qt::MetaModifier);
    EXPECT_EQ(field.cursorPosition(), 4);
    press(Qt::Key_P, Qt::MetaModifier);
    EXPECT_EQ(field.cursorPosition(), 0);
    EXPECT(field.text() == "text");

    field.selectAll();
    field.insert("asdf");
    EXPECT_EQ(list->currentIndex().row(), 0);
    press(Qt::Key_N, Qt::MetaModifier);
    EXPECT_EQ(list->currentIndex().row(), 1);
    EXPECT(field.text() == "asdf one");

    press(Qt::Key_N, Qt::ControlModifier);
    EXPECT_EQ(list->currentIndex().row(), 1);
    press(Qt::Key_P, Qt::ControlModifier);
    EXPECT_EQ(list->currentIndex().row(), 1);
    EXPECT(field.text() == "asdf one");

    press(Qt::Key_P, Qt::MetaModifier);
    EXPECT_EQ(list->currentIndex().row(), 0);
    EXPECT(field.text() == "asdf");
    press(Qt::Key_P, Qt::MetaModifier);
    EXPECT_EQ(list->currentIndex().row(), 2);
    EXPECT(field.text() == "asdf two");
}

TEST_CASE(command_backspace_deletes_to_the_start_of_the_address)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<TestSuggestionProvider>());
    field.setText("hello world!");
    field.setCursorPosition(11);
    QKeyEvent backspace { QEvent::KeyPress, Qt::Key_Backspace, Qt::ControlModifier };
    QCoreApplication::sendEvent(&field, &backspace);
    EXPECT(field.text() == "!");
    EXPECT_EQ(field.cursorPosition(), 0);
    field.undo();
    EXPECT(field.text() == "hello world!");

    field.setCursorPosition(5);
    QKeyEvent forward_delete { QEvent::KeyPress, Qt::Key_Delete, Qt::ControlModifier };
    QCoreApplication::sendEvent(&field, &forward_delete);
    EXPECT(field.text() == "hello world!");

    field.setSelection(6, 5);
    QCoreApplication::sendEvent(&field, &backspace);
    EXPECT(field.text() == "hello !");
    field.setReadOnly(true);
    QCoreApplication::sendEvent(&field, &backspace);
    EXPECT(field.text() == "hello !");
}
#endif

TEST_CASE(address_is_edited_decoded_and_copied_from_its_start_encoded)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<TestSuggestionProvider>());
    window.show();
    window.activateWindow();
    QCoreApplication::processEvents();
    field.clearFocus();

    field.set_url(URL::Parser::basic_parse("https://www.example.com/stra%C3%9Fe?q=%E6%B1%89"sv));
    EXPECT(field.text() == QStringLiteral("example.com/straße?q=汉"));

    field.setFocus();
    QCoreApplication::processEvents();
    EXPECT(field.text() == QStringLiteral("https://www.example.com/straße?q=汉"));

    auto* clipboard = QGuiApplication::clipboard();
    field.selectAll();
    field.copy_selected_text();
    EXPECT(clipboard->text() == QStringLiteral("https://www.example.com/stra%C3%9Fe?q=%E6%B1%89"));

    field.setSelection(0, QStringLiteral("https://www.example.com/straße").length());
    field.copy_selected_text();
    EXPECT(clipboard->text() == QStringLiteral("https://www.example.com/stra%C3%9Fe"));

    field.setSelection(QStringLiteral("https://www.example.com/").length(), QStringLiteral("straße").length());
    field.copy_selected_text();
    EXPECT(clipboard->text() == QStringLiteral("straße"));

    field.selectAll();
    field.cut_selected_text();
    EXPECT(clipboard->text() == QStringLiteral("https://www.example.com/stra%C3%9Fe?q=%E6%B1%89"));
    EXPECT(field.text().isEmpty());

    field.paste();
    EXPECT(field.text() == QStringLiteral("https://www.example.com/stra%C3%9Fe?q=%E6%B1%89"));
    field.clearFocus();
    EXPECT(field.text() == QStringLiteral("example.com/straße?q=汉"));

    field.set_url(URL::Parser::basic_parse("https://example.com/%C3%A9/..notes"sv));
    field.setFocus();
    QCoreApplication::processEvents();
    field.setSelection(0, QStringLiteral("https://example.com/é").length());
    field.copy_selected_text();
    EXPECT(clipboard->text() == QStringLiteral("https://example.com/%C3%A9"));
    field.setSelection(0, QStringLiteral("https://example.com/é/..").length());
    field.copy_selected_text();
    EXPECT(clipboard->text() == QStringLiteral("https://example.com/é/.."));
}

TEST_CASE(selection_made_while_clicking_into_the_field_is_kept_in_the_edited_address)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<TestSuggestionProvider>());
    window.show();
    window.activateWindow();
    QCoreApplication::processEvents();
    field.clearFocus();

    auto select_while_clicking_into_the_field = [&](QString const& text) {
        field.clearFocus();
        field.setFocus(Qt::MouseFocusReason);
        field.setSelection(field.text().indexOf(text), text.length());

        QMouseEvent release { QEvent::MouseButtonRelease, QPointF { 1, 1 }, QPointF { 1, 1 }, Qt::LeftButton, Qt::NoButton, Qt::NoModifier };
        QCoreApplication::sendEvent(&field, &release);
    };

    field.set_url(URL::Parser::basic_parse("https://user@www.example.com/stra%C3%9Fe/%E6%B1%89"sv));
    EXPECT(field.text() == QStringLiteral("user@example.com/straße/汉"));

    select_while_clicking_into_the_field(QStringLiteral("straße/汉"));
    EXPECT(field.text() == QStringLiteral("https://user@www.example.com/straße/汉"));
    EXPECT(field.selectedText() == QStringLiteral("straße/汉"));

    select_while_clicking_into_the_field(QStringLiteral("user@example"));
    EXPECT(field.selectedText() == QStringLiteral("user@www.example"));

    select_while_clicking_into_the_field(QStringLiteral("example.com"));
    EXPECT(field.selectedText() == QStringLiteral("example.com"));
}

TEST_CASE(whole_address_is_copied_encoded_before_a_click_shows_it_in_full)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<TestSuggestionProvider>());
    window.show();
    window.activateWindow();
    QCoreApplication::processEvents();
    field.clearFocus();

    field.set_url(URL::Parser::basic_parse("https://www.example.com/stra%C3%9Fe?q=1"sv));
    field.setFocus(Qt::MouseFocusReason);
    EXPECT(field.text() == QStringLiteral("example.com/straße?q=1"));

    auto* clipboard = QGuiApplication::clipboard();
    field.selectAll();
    field.copy_selected_text();
    EXPECT(clipboard->text() == QStringLiteral("https://www.example.com/stra%C3%9Fe?q=1"));

    field.setSelection(0, QStringLiteral("example.com/straße").length());
    field.copy_selected_text();
    EXPECT(clipboard->text() == QStringLiteral("example.com/straße"));

    for (auto const& authority : { QStringLiteral("localhost:3000"), QStringLiteral("user:password@localhost:3000") }) {
        field.clearFocus();
        field.set_url(URL::Parser::basic_parse(MUST(String::formatted("http://{}/caf%C3%A9/menu", authority.toUtf8().constData()))));
        field.setFocus(Qt::MouseFocusReason);

        auto selected_text = authority + QStringLiteral("/café");
        field.setSelection(0, selected_text.length());
        field.copy_selected_text();
        EXPECT(clipboard->text() == selected_text);
    }
}

TEST_CASE(domain_only_setting_updates_idle_addresses_and_preserves_the_full_url)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<TestSuggestionProvider>());
    window.show();
    window.activateWindow();
    QCoreApplication::processEvents();
    field.clearFocus();

    field.set_url(URL::Parser::basic_parse("https://www.example.com/stra%C3%9Fe?q=1#top"sv));
    EXPECT(field.text() == QStringLiteral("example.com/straße?q=1#top"));
    settings.set_appearance({ .show_domain_only = true });
    EXPECT(field.text() == QStringLiteral("example.com"));

    field.setFocus(Qt::ShortcutFocusReason);
    QCoreApplication::processEvents();
    EXPECT(field.text() == QStringLiteral("https://www.example.com/straße?q=1#top"));
    EXPECT(field.selectedText() == field.text());
    field.copy_selected_text();
    EXPECT(QGuiApplication::clipboard()->text() == QStringLiteral("https://www.example.com/stra%C3%9Fe?q=1#top"));
    field.clearFocus();
    EXPECT(field.text() == QStringLiteral("example.com"));

    auto restored = WebView::Settings::create_from_json(settings.serialize_json());
    Ladybird::LocationEdit second_field(&window, restored, make<TestSuggestionProvider>());
    second_field.set_url(URL::Parser::basic_parse("https://docs.example.com:8443/guide"sv));
    EXPECT(second_field.text() == QStringLiteral("docs.example.com:8443"));
    second_field.set_url(URL::Parser::basic_parse("http://example.com/path"sv));
    EXPECT(second_field.text() == QStringLiteral("example.com"));
    EXPECT(static_cast<QToolButton&>(second_field.site_settings_button()).text() == QStringLiteral("Not secure"));

    field.set_in_sidebar(true);
    settings.set_appearance({ .show_domain_only = false });
    EXPECT(field.text() == QStringLiteral("example.com"));
    field.set_in_sidebar(false);
    EXPECT(field.text() == QStringLiteral("example.com/straße?q=1#top"));
}

TEST_CASE(domain_only_setting_preserves_mouse_selection_and_parked_edits)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    settings.set_appearance({ .show_domain_only = true });
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<TestSuggestionProvider>());
    window.show();
    window.activateWindow();
    QCoreApplication::processEvents();
    field.clearFocus();

    field.set_url(URL::Parser::basic_parse("https://user@www.example.com/path"sv));
    EXPECT(field.text() == QStringLiteral("example.com"));
    field.setFocus(Qt::MouseFocusReason);
    field.setSelection(0, 7);
    QMouseEvent release { QEvent::MouseButtonRelease, QPointF { 1, 1 }, QPointF { 1, 1 }, Qt::LeftButton, Qt::NoButton, Qt::NoModifier };
    QCoreApplication::sendEvent(&field, &release);
    EXPECT(field.text() == QStringLiteral("https://user@www.example.com/path"));
    EXPECT(field.selectedText() == QStringLiteral("example"));

    // Even a draft identical to the shortened address belongs to the user.
    field.selectAll();
    commit_text(field, QStringLiteral("example.com"));
    field.setSelection(2, 4);
    field.park_editing_session();
    field.clearFocus();
    settings.set_appearance({ .show_domain_only = false });
    field.setFocus();
    EXPECT(field.text() == QStringLiteral("example.com"));
    EXPECT(field.selectedText() == QStringLiteral("ampl"));
}

TEST_CASE(host_that_starts_with_right_to_left_text_is_shown_with_its_scheme)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<TestSuggestionProvider>());
    window.show();
    window.activateWindow();
    QCoreApplication::processEvents();
    field.clearFocus();
    field.set_in_sidebar(true);

    field.set_url(URL::Parser::basic_parse("https://www.example.com/path"sv));
    EXPECT(field.text() == QStringLiteral("example.com"));

    field.set_url(URL::Parser::basic_parse("https://xn--mgbh0fb.example.com/path?query#fragment"sv));
    EXPECT(field.text() == QStringLiteral("https://مثال.example.com"));

    field.setFocus(Qt::MouseFocusReason);
    field.setSelection(QStringLiteral("https://").length(), QStringLiteral("مثال").length());
    QMouseEvent release { QEvent::MouseButtonRelease, QPointF { 1, 1 }, QPointF { 1, 1 }, Qt::LeftButton, Qt::NoButton, Qt::NoModifier };
    QCoreApplication::sendEvent(&field, &release);
    EXPECT(field.text() == QStringLiteral("https://مثال.example.com/path?query#fragment"));
    EXPECT(field.selectedText() == QStringLiteral("مثال"));
}

TEST_CASE(completion_with_characters_of_several_code_units_selects_only_the_completion)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<FixedSuggestionProvider>(Vector { suggestion(WebView::AutocompleteSuggestionSource::History, "https://example.com/%F0%9F%98%80"sv) }));
    window.show();
    window.activateWindow();
    field.setFocus();
    QCoreApplication::processEvents();

    commit_text(field, QStringLiteral("example.com/"));
    EXPECT(field.text() == QStringLiteral("example.com/😀"));
    EXPECT(field.selectedText() == QStringLiteral("😀"));
}

TEST_CASE(composition_is_kept_while_a_completion_is_on_display)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<FixedSuggestionProvider>(Vector { suggestion(WebView::AutocompleteSuggestionSource::History, "https://xn--wgv71a119e.jp/"sv) }));
    window.show();
    window.activateWindow();
    field.setFocus();
    QCoreApplication::processEvents();

    commit_text(field, QStringLiteral("日本語"));
    EXPECT(field.text() == QStringLiteral("日本語.jp"));
    EXPECT(field.selectedText() == QStringLiteral(".jp"));

    QInputMethodEvent composition(QStringLiteral("n"), {});
    QCoreApplication::sendEvent(&field, &composition);
    EXPECT(field.text() == QStringLiteral("日本語"));
    auto cursor_position_after_composed_text = field.inputMethodQuery(Qt::ImCursorRectangle).toRect().x();

    QInputMethodEvent cancellation;
    QCoreApplication::sendEvent(&field, &cancellation);
    EXPECT(field.text() == QStringLiteral("日本語.jp"));
    EXPECT(field.selectedText() == QStringLiteral(".jp"));

    // The cursor is drawn after the text being composed.
    field.setCursorPosition(3);
    EXPECT(cursor_position_after_composed_text > field.inputMethodQuery(Qt::ImCursorRectangle).toRect().x());
}

TEST_CASE(completion_is_shown_again_after_the_address_changes_during_a_composition)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<FixedSuggestionProvider>(Vector { suggestion(WebView::AutocompleteSuggestionSource::History, "https://example.com/"sv) }));
    window.show();
    window.activateWindow();
    field.setFocus();
    QCoreApplication::processEvents();

    QInputMethodEvent composition(QStringLiteral("n"), {});
    QCoreApplication::sendEvent(&field, &composition);
    field.set_url(URL::Parser::basic_parse("https://ladybird.org/"sv));
    EXPECT(field.text() == QStringLiteral("https://ladybird.org/"));

    field.selectAll();
    for (auto key : { Qt::Key_E, Qt::Key_X }) {
        QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, QKeySequence(key).toString().toLower());
        QCoreApplication::sendEvent(&field, &press);
    }
    EXPECT(field.text() == QStringLiteral("example.com"));
    EXPECT(field.selectedText() == QStringLiteral("ample.com"));
}

TEST_CASE(address_set_during_a_composition_is_highlighted)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<TestSuggestionProvider>());
    window.show();
    window.activateWindow();
    field.setFocus();
    QCoreApplication::processEvents();

    auto url = URL::Parser::basic_parse("https://ladybird.org/"sv);
    field.set_url(url);
    auto highlighted_address = field.grab().toImage();

    field.set_url(URL::Parser::basic_parse("https://example.com/"sv));
    QInputMethodEvent composition(QStringLiteral("n"), {});
    QCoreApplication::sendEvent(&field, &composition);
    field.set_url(url);
    EXPECT(field.grab().toImage() == highlighted_address);
}

TEST_CASE(previewed_suggestion_is_copied_as_its_serialized_url)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<FixedSuggestionProvider>(Vector {
                                                        suggestion(WebView::AutocompleteSuggestionSource::Search, "q"sv),
                                                        suggestion(WebView::AutocompleteSuggestionSource::History, "https://xn--bcher-kva.de/stra%C3%9Fe"sv),
                                                    }));
    window.show();
    window.activateWindow();
    field.setFocus();
    QCoreApplication::processEvents();

    commit_text(field, QStringLiteral("q"));
    QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
    QCoreApplication::sendEvent(&field, &down);
    EXPECT(field.text() == QStringLiteral("https://bücher.de/straße"));

    field.copy_selected_text();
    EXPECT(QGuiApplication::clipboard()->text() == QStringLiteral("https://xn--bcher-kva.de/stra%C3%9Fe"));
}

TEST_CASE(previewed_suggestion_that_reads_like_the_page_address_is_copied_as_its_serialized_url)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<FixedSuggestionProvider>(Vector {
                                                        suggestion(WebView::AutocompleteSuggestionSource::Search, "q"sv),
                                                        suggestion(WebView::AutocompleteSuggestionSource::History, "https://example.com/%C3%A9"sv),
                                                    }));
    field.set_url(URL::Parser::basic_parse("https://example.com/%c3%a9"sv));
    window.show();
    window.activateWindow();
    field.setFocus();
    QCoreApplication::processEvents();

    field.selectAll();
    commit_text(field, QStringLiteral("q"));
    QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
    QCoreApplication::sendEvent(&field, &down);
    EXPECT(field.text() == QStringLiteral("https://example.com/é"));

    field.selectAll();
    field.copy_selected_text();
    EXPECT(QGuiApplication::clipboard()->text() == QStringLiteral("https://example.com/%C3%A9"));
}

TEST_CASE(previewed_search_suggestion_is_copied_as_it_is_shown)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<FixedSuggestionProvider>(Vector {
                                                        suggestion(WebView::AutocompleteSuggestionSource::Search, "q"sv),
                                                        suggestion(WebView::AutocompleteSuggestionSource::Search, "http://example.com/café"sv),
                                                    }));
    window.show();
    window.activateWindow();
    field.setFocus();
    QCoreApplication::processEvents();

    commit_text(field, QStringLiteral("q"));
    QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
    QCoreApplication::sendEvent(&field, &down);
    EXPECT(field.text() == QStringLiteral("http://example.com/café"));

    field.selectAll();
    field.copy_selected_text();
    EXPECT(QGuiApplication::clipboard()->text() == QStringLiteral("http://example.com/café"));
}

TEST_CASE(previewed_search_suggestion_that_reads_like_the_page_address_is_copied_as_it_is_shown)
{
    auto settings = WebView::Settings::create_from_json(JsonObject {});
    QWidget window;
    Ladybird::LocationEdit field(&window, settings, make<FixedSuggestionProvider>(Vector {
                                                        suggestion(WebView::AutocompleteSuggestionSource::Search, "q"sv),
                                                        suggestion(WebView::AutocompleteSuggestionSource::Search, "http://example.com/café"sv),
                                                    }));
    field.set_url(URL::Parser::basic_parse("http://example.com/caf%C3%A9"sv));
    window.show();
    window.activateWindow();
    field.setFocus();
    QCoreApplication::processEvents();

    field.selectAll();
    commit_text(field, QStringLiteral("q"));
    QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
    QCoreApplication::sendEvent(&field, &down);
    EXPECT(field.text() == QStringLiteral("http://example.com/café"));

    field.selectAll();
    field.copy_selected_text();
    EXPECT(QGuiApplication::clipboard()->text() == QStringLiteral("http://example.com/café"));
}
