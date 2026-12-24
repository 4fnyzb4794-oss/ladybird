/*
 * Copyright (c) 2026-present, the Ladybird developers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <LibTest/TestCase.h>
#include <UI/Qt/PasswordStoreMac.h>

namespace {

static NSMutableDictionary<NSString*, NSMutableDictionary<NSString*, NSData*>*>* items;
static unsigned secret_reads;

static OSStatus add_item(CFDictionaryRef attributes, CFTypeRef*)
{
    NSDictionary* item = (__bridge NSDictionary*)attributes;
    EXPECT(item[(__bridge id)kSecClass] == (__bridge id)kSecClassGenericPassword);
    NSString* service = item[(__bridge id)kSecAttrService];
    EXPECT([service hasPrefix:@"Ladybird Passwords: https://"]);
    NSString* username = item[(__bridge id)kSecAttrAccount];
    if (!items[service])
        items[service] = [NSMutableDictionary dictionary];
    if (items[service][username])
        return errSecDuplicateItem;
    items[service][username] = item[(__bridge id)kSecValueData];
    return errSecSuccess;
}

static OSStatus copy_matching(CFDictionaryRef attributes, CFTypeRef* result)
{
    NSDictionary* query = (__bridge NSDictionary*)attributes;
    auto* logins = items[query[(__bridge id)kSecAttrService]];
    if (!logins)
        return errSecItemNotFound;
    if (query[(__bridge id)kSecReturnData]) {
        ++secret_reads;
        EXPECT(query[(__bridge id)kSecMatchLimit] == (__bridge id)kSecMatchLimitOne);
        NSData* data = logins[query[(__bridge id)kSecAttrAccount]];
        if (!data)
            return errSecItemNotFound;
        *result = (__bridge_retained CFTypeRef)data;
    } else {
        EXPECT([query[(__bridge id)kSecReturnAttributes] boolValue]);
        EXPECT(query[(__bridge id)kSecMatchLimit] == (__bridge id)kSecMatchLimitAll);
        NSMutableArray* accounts = [NSMutableArray array];
        for (NSString* username in logins)
            [accounts addObject:@ { (__bridge id)kSecAttrAccount : username }];
        *result = (__bridge_retained CFTypeRef)accounts;
    }
    return errSecSuccess;
}

static Ladybird::PasswordStore test_store()
{
    items = [NSMutableDictionary dictionary];
    secret_reads = 0;
    return { add_item, copy_matching };
}

static NSData* utf8(NSString* text)
{
    return [text dataUsingEncoding:NSUTF8StringEncoding];
}

}

TEST_CASE(apple_passwords_import_and_exact_origin_lookup)
{
    auto store = test_store();
    auto result = store.import_csv(utf8(@"\uFEFFTitle,URL,Username,Password,Notes,OTPAuth\r\n"
                                         "\"My, Site\",https://EXAMPLE.com:443/path,zoë,\" a,b\"\"c \",\"two\r\nlines\",ignored\r\n"
                                         "Other,https://example.com/,alice,second,,\r\n"
                                         "Duplicate,https://example.com/other,alice,replacement,,\r\n"
                                         "Other port,https://example.com:8443/a,alice,third,,"));
    EXPECT(result.valid_csv);
    EXPECT_EQ(result.imported, 3u);
    EXPECT_EQ(result.duplicates, 1u);
    EXPECT_EQ(result.skipped, 0u);
    EXPECT_EQ(result.failed, 0u);

    auto* accounts = store.usernames(@"https://example.com");
    EXPECT_EQ(accounts.count, 2u);
    EXPECT([accounts.firstObject isEqualToString:@"alice"]);
    EXPECT_EQ(store.usernames(@"https://sub.example.com").count, 0u);
    EXPECT_EQ(store.usernames(@"https://example.com.evil.test").count, 0u);
    EXPECT_EQ(secret_reads, 0u);
    EXPECT([store.password(@"https://example.com", @"zoë") isEqualToString:@" a,b\"c "]);
    EXPECT([store.password(@"https://example.com", @"alice") isEqualToString:@"second"]);
    EXPECT([store.password(@"https://example.com:8443", @"alice") isEqualToString:@"third"]);
    EXPECT_EQ(secret_reads, 3u);
}

TEST_CASE(password_import_skips_unsupported_entries)
{
    auto store = test_store();
    auto result = store.import_csv(utf8(@"Password,Username,URL\n"
                                         "value,name,http://example.com\n"
                                         "value,name,https://example.com@other.test/\n"
                                         "value,name,https://example.com:65536\n"
                                         "value,name,https://example.com\\@other.test\n"
                                         "value,name,https://\n"
                                         "value,name,android://com.example\n"
                                         "value,,https://example.com\n"
                                         ",name,https://example.com\n"
                                         "value,name,https://example.com/login\n"));
    EXPECT(result.valid_csv);
    EXPECT_EQ(result.skipped, 8u);
    EXPECT_EQ(result.imported, 1u);
    EXPECT_EQ(items.count, 1u);
}

TEST_CASE(password_reimport_keeps_the_original_password)
{
    auto store = test_store();
    auto first = store.import_csv(utf8(@"URL,Username,Password\rhttps://example.test,me,original\r"));
    EXPECT_EQ(first.imported, 1u);
    auto second = store.import_csv(utf8(@"URL,Username,Password\nhttps://example.test/login,me,changed\nhttps://example.test,new,other"));
    EXPECT_EQ(second.imported, 1u);
    EXPECT_EQ(second.duplicates, 1u);
    EXPECT_EQ(secret_reads, 0u);
    EXPECT([store.password(@"https://example.test", @"me") isEqualToString:@"original"]);
    EXPECT([store.password(@"https://example.test", @"new") isEqualToString:@"other"]);
}

TEST_CASE(password_import_rejects_malformed_files_before_saving)
{
    auto store = test_store();
    for (NSString* csv in @[ @"", @"URL,Username", @"URL,username,password,Password",
             @"URL,Username,Password\nhttps://example.com,a,b\nhttps://example.com,c,\"unterminated",
             @"URL,Username,Password\nhttps://example.com,name,\"bad\"quote",
             @"URL,Username,Password\nhttps://example.com,name,wrong,column" ]) {
        EXPECT(!store.import_csv(utf8(csv)).valid_csv);
    }
    EXPECT(!store.import_csv([NSData dataWithBytes:"\xff" length:1]).valid_csv);
    EXPECT(!store.import_csv([NSMutableData dataWithLength:Ladybird::PasswordStore::maximum_file_size + 1]).valid_csv);
    EXPECT_EQ(items.count, 0u);
}

TEST_CASE(password_import_reports_keychain_failures)
{
    auto store = test_store();
    store.add_item = [](CFDictionaryRef, CFTypeRef*) -> OSStatus { return errSecUserCanceled; };
    auto result = store.import_csv(utf8(@"URL,Username,Password\nhttps://example.com,a,b\nhttps://example.com,c,d"));
    EXPECT(result.valid_csv);
    EXPECT_EQ(result.failed, 2u);
    EXPECT_EQ(result.imported, 0u);
    EXPECT_EQ(items.count, 0u);
    store.copy_matching = [](CFDictionaryRef, CFTypeRef*) -> OSStatus { return errSecAuthFailed; };
    EXPECT(!store.usernames(@"https://example.com"));
    EXPECT(!store.password(@"https://example.com", @"a"));
}
