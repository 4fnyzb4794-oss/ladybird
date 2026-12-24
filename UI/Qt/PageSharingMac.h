/*
 * Copyright (c) 2026-present, the Ladybird developers.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/NonnullOwnPtr.h>
#include <AK/kmalloc.h>
#include <LibURL/Forward.h>

#include <QWidget>

class QBoxLayout;
class QToolButton;

namespace Ladybird {

class PageSharingButtons final : public QWidget {
public:
    AK_ALLOC_WITH_KMALLOC;

    explicit PageSharingButtons(QWidget& parent);
    virtual ~PageSharingButtons() override;

    void set_page_url(URL::URL const&);
    void set_vertical(bool);
    void update_icons();
    bool is_picker_open() const;

private:
    void show_picker();
    void show_airdrop();

    struct State;
    NonnullOwnPtr<State> m_state;
    QBoxLayout* m_layout { nullptr };
    QToolButton* m_share_button { nullptr };
    QToolButton* m_airdrop_button { nullptr };
};

}
