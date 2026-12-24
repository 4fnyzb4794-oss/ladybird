/*
 * Copyright (c) 2026-present, the Ladybird developers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Qt/PasswordStoreMac.h>

namespace Ladybird {

// A quoted field can contain line breaks (especially Notes), commas, and doubled quotation marks.
static NSArray<NSString*>* read_row(NSString* csv, NSUInteger& offset)
{
    NSMutableArray* fields = [NSMutableArray array];
    while (fields.count < 64) {
        bool quoted = offset < csv.length && [csv characterAtIndex:offset] == '"';
        if (quoted)
            ++offset;
        auto start = offset;
        while (offset < csv.length) {
            auto ch = [csv characterAtIndex:offset];
            if (ch == '"') {
                if (!quoted)
                    return nil;
                if (offset + 1 == csv.length || [csv characterAtIndex:offset + 1] != '"')
                    break;
                ++offset;
            } else if (!quoted && (ch == ',' || ch == '\r' || ch == '\n')) {
                break;
            }
            ++offset;
        }
        NSString* field = [csv substringWithRange:NSMakeRange(start, offset - start)];
        if (quoted) {
            if (offset == csv.length)
                return nil;
            ++offset;
            field = [field stringByReplacingOccurrencesOfString:@"\"\"" withString:@"\""];
        }
        [fields addObject:field];
        if (offset == csv.length)
            return fields;
        auto separator = [csv characterAtIndex:offset++];
        if (separator == '\r' || separator == '\n') {
            if (separator == '\r' && offset < csv.length && [csv characterAtIndex:offset] == '\n')
                ++offset;
            return fields;
        }
        if (separator != ',')
            return nil;
    }
    return nil;
}

static NSString* login_origin(NSString* address)
{
    if (![address.lowercaseString hasPrefix:@"https://"] || [address containsString:@"\\"]
        || [address rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location != NSNotFound)
        return nil;
    NSURLComponents* url = [NSURLComponents componentsWithString:address encodingInvalidCharacters:NO];
    NSString* host = url.encodedHost.lowercaseString;
    if (!host.length || url.user || url.password || [host containsString:@"%"])
        return nil;
    // Use the same origin key as the browser. Never match a parent domain or silently drop a non-default port.
    if ([host containsString:@":"] && ![host hasPrefix:@"["])
        host = [NSString stringWithFormat:@"[%@]", host];
    if (url.port && (url.port.integerValue < 1 || url.port.integerValue > 65535))
        return nil;
    if (url.port && url.port.integerValue != 443)
        return [NSString stringWithFormat:@"https://%@:%@", host, url.port];
    return [@"https://" stringByAppendingString:host];
}

// This service is separate from Ladybird's passkeys and from credentials owned by other applications.
static NSMutableDictionary* password_query(NSString* origin)
{
    return [@ {
        (__bridge id)kSecClass : (__bridge id)kSecClassGenericPassword,
        (__bridge id)kSecAttrService : [@"Ladybird Passwords: " stringByAppendingString:origin],
    } mutableCopy];
}

PasswordImportResult PasswordStore::import_csv(NSData* data) const
{
    if (!data.length || data.length > maximum_file_size)
        return {};
    NSString* csv = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    if (!csv.length)
        return {};

    NSUInteger offset = [csv characterAtIndex:0] == 0xfeff ? 1 : 0;
    NSArray<NSString*>* header = read_row(csv, offset);
    if (!header)
        return {};
    NSMutableArray* columns = [NSMutableArray array];
    for (NSString* column in header)
        [columns addObject:[column stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet].lowercaseString];
    auto url_column = [columns indexOfObject:@"url"];
    auto user_column = [columns indexOfObject:@"username"];
    auto password_column = [columns indexOfObject:@"password"];
    if (url_column == NSNotFound || user_column == NSNotFound || password_column == NSNotFound || [NSSet setWithArray:columns].count != columns.count)
        return {};

    // Check the whole file before writing anything, then process one row at a time. This avoids retaining a
    // second copy of every password for the duration of the import.
    auto first_row = offset;
    while (offset < csv.length) {
        @autoreleasepool {
            NSArray<NSString*>* row = read_row(csv, offset);
            if (!row || (row.count != columns.count && !(row.count == 1 && !row[0].length)))
                return {};
        }
    }

    PasswordImportResult result { .valid_csv = true };
    bool canceled = false;
    offset = first_row;
    while (offset < csv.length) {
        @autoreleasepool {
            NSArray<NSString*>* row = read_row(csv, offset);
            if (row.count == 1 && !row[0].length)
                continue;
            NSString* origin = login_origin(row[url_column]);
            NSString* username = row[user_column];
            NSString* password = row[password_column];
            if (!origin || !username.length || !password.length
                || [username rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location != NSNotFound
                || [password rangeOfCharacterFromSet:NSCharacterSet.newlineCharacterSet].location != NSNotFound
                || [password containsString:@"\0"]) {
                ++result.skipped;
                continue;
            }
            if (canceled) {
                ++result.failed;
                continue;
            }

            auto* attributes = password_query(origin);
            attributes[(__bridge id)kSecAttrLabel] = attributes[(__bridge id)kSecAttrService];
            attributes[(__bridge id)kSecAttrAccount] = username;
            attributes[(__bridge id)kSecValueData] = [password dataUsingEncoding:NSUTF8StringEncoding];
            auto status = add_item((__bridge CFDictionaryRef)attributes, nullptr);
            if (status == errSecSuccess)
                ++result.imported;
            else if (status == errSecDuplicateItem)
                ++result.duplicates;
            else {
                canceled = status == errSecUserCanceled;
                ++result.failed;
            }
        }
    }
    return result;
}

NSArray<NSString*>* PasswordStore::usernames(NSString* origin) const
{
    // Only ask for metadata until the user explicitly chooses an account.
    auto* query = password_query(origin);
    query[(__bridge id)kSecMatchLimit] = (__bridge id)kSecMatchLimitAll;
    query[(__bridge id)kSecReturnAttributes] = @YES;
    CFTypeRef result = nullptr;
    auto status = copy_matching((__bridge CFDictionaryRef)query, &result);
    if (status == errSecItemNotFound)
        return @[];
    if (status != errSecSuccess)
        return nil;
    NSArray* items = (__bridge_transfer NSArray*)result;
    NSMutableArray* usernames = [NSMutableArray array];
    for (NSDictionary* item in items) {
        NSString* username = item[(__bridge id)kSecAttrAccount];
        if ([username isKindOfClass:NSString.class] && username.length)
            [usernames addObject:username];
    }
    return [usernames sortedArrayUsingSelector:@selector(compare:)];
}

NSString* PasswordStore::password(NSString* origin, NSString* username) const
{
    auto* query = password_query(origin);
    query[(__bridge id)kSecAttrAccount] = username;
    query[(__bridge id)kSecMatchLimit] = (__bridge id)kSecMatchLimitOne;
    query[(__bridge id)kSecReturnData] = @YES;
    CFTypeRef result = nullptr;
    if (copy_matching((__bridge CFDictionaryRef)query, &result) != errSecSuccess)
        return nil;
    return [[NSString alloc] initWithData:(__bridge_transfer NSData*)result encoding:NSUTF8StringEncoding];
}

}
