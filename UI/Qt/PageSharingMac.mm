/*
 * Copyright (c) 2026-present, the Ladybird developers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Qt/CardDialog.h>
#include <UI/Qt/Conversions.h>
#include <UI/Qt/Icon.h>
#include <UI/Qt/MacWindow.h>
#include <UI/Qt/PageSharingMac.h>
#include <UI/Qt/Theme.h>

#include <QBoxLayout>
#include <QToolButton>

#import <AppKit/AppKit.h>

// AppKit holds its delegates weakly. Each browser window keeps its own picker and AirDrop session.
@interface LadybirdPageSharing : NSObject <NSSharingServicePickerDelegate, NSSharingServiceDelegate>
@property (strong) NSSharingServicePicker* picker;
@property (strong) NSSharingService* airDrop;
@property (weak) NSWindow* sourceWindow;
- (void)closePicker;
@end

@implementation LadybirdPageSharing

- (void)closePicker
{
    // The dismissal callback can arrive after navigation has already replaced the page.
    auto* picker = self.picker;
    self.picker = nil;
    [picker close];
}

- (void)sharingServicePicker:(NSSharingServicePicker*)picker didChooseSharingService:(NSSharingService*)service
{
    if (self.picker == picker)
        self.picker = nil;
}

- (NSWindow*)sharingService:(NSSharingService*)service sourceWindowForShareItems:(NSArray*)items sharingContentScope:(NSSharingContentScope*)scope
{
    if (scope)
        *scope = NSSharingContentScopeFull;
    return self.sourceWindow;
}

- (void)sharingService:(NSSharingService*)service didShareItems:(NSArray*)items
{
    self.airDrop = nil;
}

- (void)sharingService:(NSSharingService*)service didFailToShareItems:(NSArray*)items error:(NSError*)error
{
    self.airDrop = nil;
    if (self.sourceWindow && !([error.domain isEqualToString:NSCocoaErrorDomain] && error.code == NSUserCancelledError))
        [[NSAlert alertWithError:error] beginSheetModalForWindow:self.sourceWindow completionHandler:nil];
}

@end

namespace Ladybird {

struct PageSharingButtons::State {
    AK_ALLOC_WITH_KMALLOC;

    LadybirdPageSharing* sharing { [LadybirdPageSharing new] };
    NSURL* url { nil };
};

PageSharingButtons::PageSharingButtons(QWidget& parent)
    : QWidget(&parent)
    , m_state(make<State>())
    , m_layout(new QBoxLayout(QBoxLayout::LeftToRight, this))
{
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(2);

    auto add_button = [&](QString const& name, QString const& label) {
        auto* button = new QToolButton(this);
        button->setObjectName(name);
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setFixedSize(28, 26);
        button->setIconSize({ 16, 16 });
        button->setToolTip(label);
        button->setAccessibleName(label);
        m_layout->addWidget(button);
        return button;
    };
    m_share_button = add_button("LadybirdShareButton", "Share Page");
    m_airdrop_button = add_button("LadybirdAirDropButton", "Share via AirDrop");
    // AppKit expects the picker to be presented on mouse down.
    connect(m_share_button, &QToolButton::pressed, this, &PageSharingButtons::show_picker);
    connect(m_airdrop_button, &QToolButton::clicked, this, &PageSharingButtons::show_airdrop);
    setEnabled(false);
    update_icons();
}

PageSharingButtons::~PageSharingButtons()
{
    [m_state->sharing closePicker];
}

void PageSharingButtons::set_page_url(URL::URL const& url)
{
    [m_state->sharing closePicker];
    // A file URL would share the contents of the file. Only offer credential-free web links.
    m_state->url = url.scheme().is_one_of("http"sv, "https"sv) && !url.includes_credentials() ? url_to_ns_url(url) : nil;
    setEnabled(m_state->url != nil);
}

void PageSharingButtons::set_vertical(bool vertical)
{
    m_layout->setDirection(vertical ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
}

void PageSharingButtons::update_icons()
{
    auto palette = Theme::chrome_palette(*this);
    auto activity = ChromeStyle::window_activity(*this);
    m_share_button->setIcon(create_chrome_icon(ChromeIcon::Share, palette, activity));
    m_airdrop_button->setIcon(create_chrome_icon(ChromeIcon::AirDrop, palette, activity));
}

bool PageSharingButtons::is_picker_open() const
{
    return m_state->sharing.picker != nil;
}

void PageSharingButtons::show_picker()
{
    auto* view = appkit_view_of(*window());
    if (!view || !m_state->url)
        return;
    auto* sharing = m_state->sharing;
    if (sharing.picker) {
        [sharing closePicker];
        return;
    }

    // The button is a non-native child. Map it into the window's AppKit view in logical points.
    auto position = m_share_button->mapTo(window(), QPoint {});
    auto anchor = NSMakeRect(position.x(), position.y(), m_share_button->width(), m_share_button->height());
    if (!view.isFlipped)
        anchor.origin.y = NSHeight(view.bounds) - NSMaxY(anchor);
    sharing.picker = [[NSSharingServicePicker alloc] initWithItems:@[ m_state->url ]];
    sharing.picker.delegate = sharing;
    [sharing.picker showRelativeToRect:anchor ofView:view preferredEdge:view.isFlipped ? NSMaxYEdge : NSMinYEdge];
}

void PageSharingButtons::show_airdrop()
{
    auto* view = appkit_view_of(*window());
    auto* sharing = m_state->sharing;
    if (!view || !m_state->url || sharing.airDrop)
        return;
    [sharing closePicker];
    auto* service = [NSSharingService sharingServiceNamed:NSSharingServiceNameSendViaAirDrop];
    NSArray* items = @[ m_state->url ];
    if (![service canPerformWithItems:items]) {
        show_notice_dialog(window(), "AirDrop", "AirDrop is unavailable", "Check that AirDrop is available on this Mac and try again.");
        return;
    }

    sharing.sourceWindow = view.window;
    sharing.airDrop = service;
    service.delegate = sharing;
    [service performWithItems:items];
}

}
