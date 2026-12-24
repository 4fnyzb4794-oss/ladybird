/*
 * Copyright (c) 2026-present, the Ladybird developers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Forward.h>
#include <AK/Function.h>

namespace Ladybird {

void import_passwords();
void choose_saved_login(StringView origin, Function<void(Utf16String const& username, Utf16String const& password)>);

}
