// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cstddef>
#include <string>

namespace d1l {
// The HTTP status has already been received. Only a complete, short body is useful
// for an optional report ID/error. Never drain an unbounded response to obtain it.
template<class Read>
std::string readReportReply(Read read) {
    constexpr std::size_t limit = 16 * 1024;
    char chunk[4096];
    std::string text;
    while (text.size() < limit) {
        const auto wanted = std::min(sizeof chunk, limit - text.size());
        std::size_t got = 0;
        if (!read(chunk, wanted, got) || got > wanted) return {};
        if (got == 0) return text;
        text.append(chunk, got);
    }
    // Without EOF even a syntactically valid prefix is not necessarily the real reply.
    return {};
}
}
