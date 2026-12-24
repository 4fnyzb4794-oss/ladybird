/*
 * Copyright (c) 2026-present, the Ladybird developers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <LibWebView/StringConversionsMacOS.h>
#include <UI/Qt/PasswordManagerMac.h>
#include <UI/Qt/PasswordStoreMac.h>

#import <AppKit/AppKit.h>
#import <LocalAuthentication/LocalAuthentication.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

namespace Ladybird {

static void show_notice(NSWindow* window, NSString* title, NSString* text)
{
    if (!window.visible)
        return;
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = title;
    alert.informativeText = text;
    [alert beginSheetModalForWindow:window completionHandler:nil];
}

static void import_file(NSWindow* window, NSURL* url)
{
    @autoreleasepool {
        NSNumber* regular_file = nil;
        [url getResourceValue:&regular_file forKey:NSURLIsRegularFileKey error:nil];
        NSNumber* size = nil;
        [url getResourceValue:&size forKey:NSURLFileSizeKey error:nil];
        NSFileHandle* file = regular_file.boolValue && size.unsignedLongLongValue <= PasswordStore::maximum_file_size ? [NSFileHandle fileHandleForReadingFromURL:url error:nil] : nil;
        NSData* data = [file readDataUpToLength:PasswordStore::maximum_file_size + 1 error:nil];
        [file closeAndReturnError:nil];

        auto result = data.length == size.unsignedLongLongValue ? PasswordStore {}.import_csv(data) : PasswordImportResult {};
        dispatch_async(dispatch_get_main_queue(), ^{
            if (!result.valid_csv) {
                show_notice(window, @"Couldn’t import passwords", @"Choose a UTF-8 CSV from Apple Passwords up to 16 MB with URL, Username and Password columns. No logins were saved.");
                return;
            }
            NSString* summary = [NSString stringWithFormat:@"Saved to Keychain    %lu\nAlready saved    %lu\nUnsupported    %lu\nCouldn’t save    %lu\n\nDelete the unencrypted CSV once you’ve verified the import.", result.imported, result.duplicates, result.skipped, result.failed];
            show_notice(window, @"Password import finished", summary);
        });
    }
}

void import_passwords()
{
    NSWindow* window = NSApp.mainWindow;
    if (!window)
        return;
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel.allowedContentTypes = @[ UTTypeCommaSeparatedText ];
    panel.prompt = @"Import";
    panel.message = @"Choose an Apple Passwords CSV. Ladybird will add HTTPS logins to your Mac keychain and leave existing logins unchanged.";
    [panel beginSheetModalForWindow:window
                  completionHandler:^(NSModalResponse response) {
                      if (response != NSModalResponseOK)
                          return;
                      NSURL* url = panel.URL;
                      dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
                          import_file(window, url);
                      });
                  }];
}

using FillLogin = void (^)(NSString* username, NSString* password);

static void authenticate_and_fill(NSWindow* window, NSString* origin, NSString* username, FillLogin fill)
{
    LAContext* context = [[LAContext alloc] init];
    NSString* reason = [NSString stringWithFormat:@"Fill a saved login for %@.", origin];
    [context evaluatePolicy:LAPolicyDeviceOwnerAuthentication
            localizedReason:reason
                      reply:^(BOOL verified, NSError* error) {
                          // LocalAuthentication replies on a private queue. Read only this account, after approval.
                          if (!verified && (error.code == LAErrorUserCancel || error.code == LAErrorSystemCancel))
                              return;
                          NSString* password = verified ? PasswordStore {}.password(origin, username) : nil;
                          dispatch_async(dispatch_get_main_queue(), ^{
                              if (!window.mainWindow)
                                  return;
                              if (!password.length) {
                                  show_notice(window, @"Couldn’t fill saved login", @"Ladybird could not verify your identity or read the password from your Mac keychain.");
                                  return;
                              }
                              fill(username, password);
                          });
                      }];
}

static void show_account_picker(NSWindow* window, NSString* origin, NSArray<NSString*>* accounts, FillLogin fill)
{
    if (!window.mainWindow)
        return;
    if (!accounts) {
        show_notice(window, @"Couldn’t read saved logins", @"Check that your Mac keychain is unlocked and try again.");
        return;
    }
    if (!accounts.count) {
        show_notice(window, @"No saved logins", [NSString stringWithFormat:@"Ladybird has no login for %@. Choose File → Import Passwords… to add logins from Apple Passwords.", origin]);
        return;
    }

    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = @"Fill saved login?";
    alert.informativeText = [NSString stringWithFormat:@"The selected login will be shared with %@.", origin];
    NSPopUpButton* picker = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(0, 0, 320, 26) pullsDown:NO];
    [picker addItemsWithTitles:accounts];
    alert.accessoryView = picker;
    [alert addButtonWithTitle:@"Fill"].keyEquivalent = @"";
    [alert addButtonWithTitle:@"Cancel"].keyEquivalent = @"\r";
    [alert beginSheetModalForWindow:window
                  completionHandler:^(NSModalResponse answer) {
                      if (answer != NSAlertFirstButtonReturn || picker.indexOfSelectedItem < 0)
                          return;
                      authenticate_and_fill(window, origin, accounts[picker.indexOfSelectedItem], fill);
                  }];
}

void choose_saved_login(StringView site, Function<void(Utf16String const&, Utf16String const&)> on_fill)
{
    NSWindow* window = NSApp.mainWindow;
    if (!window)
        return;
    NSString* origin = WebView::string_to_ns_string(site);
    __block auto fill = move(on_fill);
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        NSArray<NSString*>* accounts = PasswordStore {}.usernames(origin);
        dispatch_async(dispatch_get_main_queue(), ^{
            show_account_picker(window, origin, accounts, ^(NSString* username, NSString* password) {
                fill(WebView::ns_string_to_utf16_string(username), WebView::ns_string_to_utf16_string(password));
            });
        });
    });
}

}
