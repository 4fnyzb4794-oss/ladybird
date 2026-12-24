/*
 * Copyright (c) 2026-present, the Ladybird developers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#import <Foundation/Foundation.h>
#import <Security/Security.h>

namespace Ladybird {

struct PasswordImportResult {
    bool valid_csv { false };
    NSUInteger imported { 0 };
    NSUInteger duplicates { 0 };
    NSUInteger skipped { 0 };
    NSUInteger failed { 0 };
};

// Each operation can block, including when Keychain asks for permission. Call these off the UI thread.
struct PasswordStore {
    static constexpr NSUInteger maximum_file_size = 16 * 1024 * 1024;

    PasswordImportResult import_csv(NSData*) const;
    NSArray<NSString*>* usernames(NSString* origin) const;
    NSString* password(NSString* origin, NSString* username) const;

    // The tests supply an in-memory keychain.
    decltype(&SecItemAdd) add_item { SecItemAdd };
    decltype(&SecItemCopyMatching) copy_matching { SecItemCopyMatching };
};

}
