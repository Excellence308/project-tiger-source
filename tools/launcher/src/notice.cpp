// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Project Tiger launcher - the maintenance notice, the pure parts (see notice.h).
#include "notice.h"

#include <algorithm>
#include <cstdio>

#include "d1l/json.h"
#include "update.h"

namespace d1l {
namespace {

// Control characters (C0, DEL, C1) and the bidi and format controls that can reorder or hide text: a message with one is rejected.
bool forbidden(unsigned c) {
    return c < 0x20 || c == 0x7f || (c >= 0x80 && c <= 0x9f) || c == 0x200e || c == 0x200f || (c >= 0x202a && c <= 0x202e) ||
           (c >= 0x2066 && c <= 0x2069);
}

// True when `s` is not valid UTF-8 (a stray continuation byte, an overlong form, a surrogate, above U+10FFFF, a cut sequence) or holds a
// forbidden character.
bool badText(const std::string& s) {
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            if (forbidden(c)) return true;
            ++i;
            continue;
        }
        std::size_t len = 0;
        unsigned cp = 0, least = 0;
        if (c >= 0xC2 && c <= 0xDF) { len = 2; cp = c & 0x1F; least = 0x80; }
        else if (c >= 0xE0 && c <= 0xEF) { len = 3; cp = c & 0x0F; least = 0x800; }
        else if (c >= 0xF0 && c <= 0xF4) { len = 4; cp = c & 0x07; least = 0x10000; }
        else return true;  // a continuation byte on its own, 0xC0/0xC1, or 0xF5 and up
        if (i + len > s.size()) return true;
        for (std::size_t k = 1; k < len; ++k) {
            const unsigned char cc = static_cast<unsigned char>(s[i + k]);
            if ((cc & 0xC0) != 0x80) return true;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (cp < least || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF) || forbidden(cp)) return true;
        i += len;
    }
    return false;
}

std::string trimmed(const std::string& s) {
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    std::size_t a = 0, b = s.size();
    while (a < b && space(s[a])) ++a;
    while (b > a && space(s[b - 1])) --b;
    return s.substr(a, b - a);
}

}  // namespace

std::string noticeUrl(std::string_view releaseUrl, std::string_view override) {
    std::string url;
    if (!override.empty()) {
        url = std::string(override);
    } else {
        const std::size_t scheme = releaseUrl.find("://");
        if (scheme == std::string_view::npos) return {};
        const std::size_t end = releaseUrl.find_first_of("/?#", scheme + 3);
        url = std::string(releaseUrl.substr(0, end)) + kNoticePath;
    }
    return urlAllowed(url) ? url : std::string();
}

Notice parseNotice(std::string_view text) {
    Notice none;
    if (text.empty() || text.size() > kNoticeMaxBytes) return none;
    Json doc;
    std::string error;
    if (!Json::parse(text, doc, error) || !doc.isObject()) return none;
    const Json* version = doc.find("version");
    if (!version || version->type() != Json::Type::Number || version->asString() != "1") return none;
    long long start = 0;
    if (const Json* s = doc.find("start")) {
        if (s->type() != Json::Type::Number) return none;
        const std::string& digits = s->asString();
        if (digits.empty() || digits.size() > 11) return none;  // at most kNoticeStartMax (11 digits)
        for (char c : digits) {
            if (c < '0' || c > '9') return none;  // a sign, a fraction or an exponent
        }
        start = std::stoll(digits);
    }
    const Json* message = doc.find("message");
    if (!message) return none;
    if (!message->isString()) return none;
    const std::string text8 = trimmed(message->asString());
    if (text8.empty()) return none;
    if (text8.size() > kNoticeMessageMax || badText(text8)) return none;
    return Notice{true, start, text8};
}

bool noticeActive(const Notice& n, long long nowUnix) {
    if (!n.present || n.message.empty()) return false;
    return n.start == 0 || nowUnix < n.start + kNoticeLingerSeconds;
}

std::string noticeCountdown(long long start, long long nowUnix) {
    const long long left = start - nowUnix;
    if (left <= 0) return "now";
    if (left < 60) return "in less than a minute";
    const long long minutes = (left + 59) / 60;
    if (minutes < 60) return "in " + std::to_string(minutes) + " min";
    const long long hours = minutes / 60;
    if (hours < 24) {
        const long long rest = minutes % 60;
        return "in " + std::to_string(hours) + " h" + (rest ? " " + std::to_string(rest) + " min" : std::string());
    }
    const long long days = hours / 24, restHours = hours % 24;
    return "in " + std::to_string(days) + " d" + (restHours ? " " + std::to_string(restHours) + " h" : std::string());
}

std::string noticeBannerText(const Notice& n, long long nowUnix, std::string_view localTime) {
    if (!noticeActive(n, nowUnix)) return {};
    if (n.start <= 0) return n.message;
    const std::string countdown = noticeCountdown(n.start, nowUnix);
    if (countdown == "now") return n.message + " (now)";
    return n.message + " (" + (localTime.empty() ? std::string() : std::string(localTime) + ", ") + countdown + ")";
}

std::string noticeFileContent(const Notice& n, long long nowUnix) {
    if (!noticeActive(n, nowUnix)) return {};
    return "v1\n" + std::to_string(n.start) + "\n" + n.message + "\n";
}

std::vector<std::pair<std::string, std::string>> sessionEnvAdditions(bool hosted, bool noticeOff, std::string_view noticeFile, std::string_view markFile,
                                                                     std::string_view itemsUrl, std::string_view reportRequest, std::string_view reportResult) {
    std::vector<std::pair<std::string, std::string>> out = {{kNoticeFileEnv, noticeOff ? std::string() : std::string(noticeFile)},
                                                            {kMarkFileEnv, std::string(markFile)},
                                                            {kReportRequestEnv, std::string(reportRequest)},
                                                            {kReportResultEnv, std::string(reportResult)}};
    out.emplace_back(kItemsUrlEnv, hosted ? std::string() : std::string(itemsUrl));
    out.emplace_back(kLauncherServersEnv, hosted ? "ours" : "this-pc");
    return out;
}

std::string markFileName(int year, int month, int day, int hour, int minute, int second) {
    char buf[48];
    std::snprintf(buf, sizeof buf, "marks-%04d%02d%02d-%02d%02d%02d.tsv", year, month, day, hour, minute, second);
    return buf;
}

bool isMarkFileName(std::string_view name) {
    // marks-yyyymmdd-hhmmss.tsv: 6 + 8 + 1 + 6 + 4 characters
    if (name.size() != 25 || name.substr(0, 6) != "marks-" || name[14] != '-' || name.substr(21) != ".tsv") return false;
    for (std::size_t i = 6; i < 21; ++i) {
        if (i == 14) continue;
        if (name[i] < '0' || name[i] > '9') return false;
    }
    return true;
}

std::string newestMarkFile(const std::vector<std::string>& names) {
    std::string best;
    for (const std::string& n : names) {
        if (isMarkFileName(n) && n > best) best = n;
    }
    return best;
}

}  // namespace d1l
