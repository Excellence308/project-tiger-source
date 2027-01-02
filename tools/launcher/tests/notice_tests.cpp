// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Unit tests for the maintenance notice (src/notice.h): the address (and its override), the strict parse (valid, none, bad version, overlong,
// control characters, bad start), the banner and countdown, the 5-minute expiry, the bytes of the file for the emulator, the mark file names.
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "notice.h"

namespace {

int failures = 0;
void expect(bool ok, const char* what, int line) {
    if (!ok) {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
        ++failures;
    }
}
#define EXPECT(cond) expect((cond), #cond, __LINE__)

std::string doc(const std::string& version, const std::string& start, const std::string& message) {
    std::string d = "{\"version\": " + version;
    if (!start.empty()) d += ", \"start\": " + start;
    d += ", \"message\": \"" + message + "\"}";
    return d;
}

void address() {
    EXPECT(d1l::noticeUrl("https://example.test/repos/x/releases/latest", "") == "https://example.test/api/notice");
    EXPECT(d1l::noticeUrl("https://example.test", "") == "https://example.test/api/notice");
    EXPECT(d1l::noticeUrl("no-scheme", "").empty());
    EXPECT(d1l::noticeUrl("https://example.test/x", "https://other.test/n.json") == "https://other.test/n.json");  // the override as it is
    EXPECT(d1l::noticeUrl("https://example.test/x", "http://other.test/n.json").empty());                          // https only
    EXPECT(std::string(d1l::kNoticePath) == "/api/notice");
    EXPECT(std::string(d1l::kNoticeUrlEnv) == "D1_NOTICE_URL" && std::string(d1l::kNoNoticeEnv) == "D1_NO_NOTICE");
    EXPECT(std::string(d1l::kNoticeFileEnv) == "D1_NOTICE_FILE" && std::string(d1l::kMarkFileEnv) == "D1_MARK_FILE");
    EXPECT(std::string(d1l::kReportRequestEnv) == "D1_REPORT_REQUEST" && std::string(d1l::kReportResultEnv) == "D1_REPORT_RESULT");
    EXPECT(std::string(d1l::kLauncherServersEnv) == "D1_LAUNCHER_SERVERS");
}

void parsing() {
    d1l::Notice n = d1l::parseNotice(doc("1", "1796000000", "Servers restart soon."));
    EXPECT(n.present && n.start == 1796000000 && n.message == "Servers restart soon.");
    n = d1l::parseNotice(doc("1", "0", "  padded  "));
    EXPECT(n.present && n.start == 0 && n.message == "padded");
    n = d1l::parseNotice(doc("1", "", "no start given"));
    EXPECT(n.present && n.start == 0);
    n = d1l::parseNotice(doc("1", "5", "caf\\u00e9 \\u2014 ok"));  // escapes decode to UTF-8
    EXPECT(n.present && n.message == "caf\xc3\xa9 \xe2\x80\x94 ok");
    // no notice
    EXPECT(!d1l::parseNotice("{\"version\": 1}").present);
    EXPECT(!d1l::parseNotice(doc("1", "5", "")).present);
    EXPECT(!d1l::parseNotice(doc("1", "5", "   ")).present);
    // bad version
    EXPECT(!d1l::parseNotice(doc("2", "5", "x")).present);
    EXPECT(!d1l::parseNotice(doc("0", "5", "x")).present);
    EXPECT(!d1l::parseNotice("{\"version\": \"1\", \"message\": \"x\"}").present);
    EXPECT(!d1l::parseNotice("{\"message\": \"x\"}").present);
    // not a document
    EXPECT(!d1l::parseNotice("").present && !d1l::parseNotice("not json").present && !d1l::parseNotice("[1]").present);
    EXPECT(!d1l::parseNotice("{\"version\": 1, \"message\": 5}").present);
}

void limits() {
    EXPECT(d1l::parseNotice(doc("1", "0", std::string(200, 'a'))).present);
    EXPECT(!d1l::parseNotice(doc("1", "0", std::string(201, 'a'))).present);  // 200 bytes at most
    std::string two;
    for (int i = 0; i < 101; ++i) two += "\\u00e9";  // 202 bytes of UTF-8
    EXPECT(!d1l::parseNotice(doc("1", "0", two)).present);
    EXPECT(!d1l::parseNotice(doc("1", "0", std::string(5000, 'a'))).present);  // over 4 KiB: not ours
    // control characters
    EXPECT(!d1l::parseNotice(doc("1", "0", "a\\nb")).present);
    EXPECT(!d1l::parseNotice(doc("1", "0", "a\\tb")).present);
    EXPECT(!d1l::parseNotice(doc("1", "0", "a\\u0001b")).present);
    EXPECT(!d1l::parseNotice(doc("1", "0", "a\\u007fb")).present);
    EXPECT(!d1l::parseNotice(doc("1", "0", "a\\u0085b")).present);
    EXPECT(!d1l::parseNotice(doc("1", "0", "a\\u202eb")).present);
    EXPECT(d1l::parseNotice(doc("1", "0", "\\n trimmed edges are fine \\r\\n")).message == "trimmed edges are fine");
    // start
    EXPECT(!d1l::parseNotice(doc("1", "-1", "x")).present);
    EXPECT(!d1l::parseNotice(doc("1", "1.5", "x")).present);
    EXPECT(!d1l::parseNotice(doc("1", "1e3", "x")).present);
    EXPECT(!d1l::parseNotice(doc("1", "\"5\"", "x")).present);
    EXPECT(!d1l::parseNotice(doc("1", "null", "x")).present);
    EXPECT(!d1l::parseNotice(doc("1", "99999999999999999999", "x")).present);
    EXPECT(d1l::parseNotice(doc("1", "99999999999", "x")).present);   // 11 digits: the largest
    EXPECT(!d1l::parseNotice(doc("1", "100000000000", "x")).present);  // 12 digits
    // UTF-8 that is not valid (raw bytes in the document, as a server could send them)
    const auto raw = [](const std::string& m) { return "{\"version\": 1, \"message\": \"" + m + "\"}"; };
    EXPECT(d1l::parseNotice(raw("caf\xc3\xa9 \xf0\x9f\x98\x80")).present);  // valid 2- and 4-byte forms
    EXPECT(!d1l::parseNotice(raw("a\x80z")).present);              // stray continuation byte
    EXPECT(!d1l::parseNotice(raw("a\xc0\xafz")).present);          // overlong '/'
    EXPECT(!d1l::parseNotice(raw("a\xe0\x80\xafz")).present);      // overlong 3-byte
    EXPECT(!d1l::parseNotice(raw("a\xed\xa0\x80z")).present);      // a surrogate, encoded
    EXPECT(!d1l::parseNotice(raw("a\xf4\x90\x80\x80z")).present);  // above U+10FFFF
    EXPECT(!d1l::parseNotice(raw("a\xc3")).present);               // cut sequence
    EXPECT(!d1l::parseNotice(raw("a\xffz")).present);
    EXPECT(!d1l::parseNotice(doc("1", "0", "a\\ud800b")).present);  // a lone surrogate escape
    EXPECT(!d1l::parseNotice(doc("1", "0", "a\\udc00b")).present);
}

void banner() {
    const long long start = 1796000000;
    const d1l::Notice n{true, start, "Restart"};
    EXPECT(d1l::noticeCountdown(start, start - 12 * 60) == "in 12 min");
    EXPECT(d1l::noticeCountdown(start, start - 12 * 60 - 30) == "in 13 min");  // rounds up
    EXPECT(d1l::noticeCountdown(start, start - 30) == "in less than a minute");
    EXPECT(d1l::noticeCountdown(start, start - 65 * 60) == "in 1 h 5 min");
    EXPECT(d1l::noticeCountdown(start, start - 2 * 3600) == "in 2 h");
    EXPECT(d1l::noticeCountdown(start, start - 51 * 3600) == "in 2 d 3 h");
    EXPECT(d1l::noticeCountdown(start, start) == "now" && d1l::noticeCountdown(start, start + 10) == "now");
    EXPECT(d1l::noticeBannerText(n, start - 12 * 60, "14:30") == "Restart (14:30, in 12 min)");
    EXPECT(d1l::noticeBannerText(n, start - 12 * 60, "") == "Restart (in 12 min)");
    EXPECT(d1l::noticeBannerText(n, start + 1, "14:30") == "Restart (now)");
    EXPECT(d1l::noticeBannerText({true, 0, "Plain"}, start, "x") == "Plain");  // no start: the message alone, for as long as it is sent
    EXPECT(d1l::noticeBannerText({}, start, "x").empty());
}

void expiry() {
    const long long start = 1796000000;
    const d1l::Notice n{true, start, "Restart"};
    EXPECT(d1l::noticeActive(n, start - 100000));
    EXPECT(d1l::noticeActive(n, start));
    EXPECT(d1l::noticeActive(n, start + 299));
    EXPECT(!d1l::noticeActive(n, start + 300));  // 5 minutes after the start
    EXPECT(!d1l::noticeActive(n, start + 3600));
    EXPECT(d1l::noticeActive({true, 0, "No time"}, start + 999999));
    EXPECT(!d1l::noticeActive({}, start));
    EXPECT(!d1l::noticeActive({true, 0, ""}, start));
}

void fileContent() {
    const long long start = 1796000000;
    EXPECT(d1l::noticeFileContent({true, start, "Restart soon"}, start - 60) == std::string("v1\n1796000000\nRestart soon\n"));
    EXPECT(d1l::noticeFileContent({true, 0, "Plain"}, start) == std::string("v1\n0\nPlain\n"));
    EXPECT(d1l::noticeFileContent({true, 0, "caf\xc3\xa9"}, 0) == std::string("v1\n0\ncaf\xc3\xa9\n"));  // UTF-8 bytes as they are
    EXPECT(d1l::noticeFileContent({}, start).empty());                                      // no notice: no file
    EXPECT(d1l::noticeFileContent({true, start, "Over"}, start + 300).empty());              // expired: no file
}

void marks() {
    EXPECT(d1l::markFileName(2026, 12, 15, 9, 5, 7) == "marks-20261215-090507.tsv");
    EXPECT(d1l::isMarkFileName("marks-20261215-090507.tsv"));
    EXPECT(!d1l::isMarkFileName("marks-20261215-090507.txt") && !d1l::isMarkFileName("marks-2026121-0905070.tsv") && !d1l::isMarkFileName("notes.tsv"));
    EXPECT(!d1l::isMarkFileName("marks-2026121x-090507.tsv"));
    EXPECT(d1l::newestMarkFile({"marks-20261214-235959.tsv", "x.log", "marks-20261215-000001.tsv", "marks-20261101-120000.tsv"}) == "marks-20261215-000001.tsv");
    EXPECT(d1l::newestMarkFile({"a", "b"}).empty() && d1l::newestMarkFile({}).empty());
}

void envAdditions() {
    using Pairs = std::vector<std::pair<std::string, std::string>>;
    // our servers: D1_ITEMS_URL is there (empty = removed from the block) before the servers one
    EXPECT(d1l::sessionEnvAdditions(true, false, "N.txt", "M.tsv") ==
           (Pairs{{"D1_NOTICE_FILE", "N.txt"}, {"D1_MARK_FILE", "M.tsv"}, {"D1_REPORT_REQUEST", ""}, {"D1_REPORT_RESULT", ""}, {"D1_ITEMS_URL", ""}, {"D1_LAUNCHER_SERVERS", "ours"}}));
    EXPECT(d1l::sessionEnvAdditions(true, false, "N.txt", "M.tsv", "http://127.0.0.1:50123") ==
           (Pairs{{"D1_NOTICE_FILE", "N.txt"}, {"D1_MARK_FILE", "M.tsv"}, {"D1_REPORT_REQUEST", ""}, {"D1_REPORT_RESULT", ""}, {"D1_ITEMS_URL", ""}, {"D1_LAUNCHER_SERVERS", "ours"}}));  // Our servers: no item manager
    // This PC: its own item manager; removed without one (never the shell's)
    EXPECT(d1l::sessionEnvAdditions(false, false, "N.txt", "M.tsv", "http://127.0.0.1:50123") ==
           (Pairs{{"D1_NOTICE_FILE", "N.txt"}, {"D1_MARK_FILE", "M.tsv"}, {"D1_REPORT_REQUEST", ""}, {"D1_REPORT_RESULT", ""}, {"D1_ITEMS_URL", "http://127.0.0.1:50123"}, {"D1_LAUNCHER_SERVERS", "this-pc"}}));
    EXPECT(d1l::sessionEnvAdditions(false, false, "N.txt", "M.tsv") ==
           (Pairs{{"D1_NOTICE_FILE", "N.txt"}, {"D1_MARK_FILE", "M.tsv"}, {"D1_REPORT_REQUEST", ""}, {"D1_REPORT_RESULT", ""}, {"D1_ITEMS_URL", ""}, {"D1_LAUNCHER_SERVERS", "this-pc"}}));
    // the off switch and an unknown data folder: the variable is dropped (empty value), never set empty; the servers one is always last and set
    EXPECT(d1l::sessionEnvAdditions(false, true, "N.txt", "M.tsv")[0].second.empty());
    EXPECT(d1l::sessionEnvAdditions(false, false, "N.txt", "M.tsv", "", "Q.json", "R.json") ==
           (Pairs{{"D1_NOTICE_FILE", "N.txt"}, {"D1_MARK_FILE", "M.tsv"}, {"D1_REPORT_REQUEST", "Q.json"}, {"D1_REPORT_RESULT", "R.json"}, {"D1_ITEMS_URL", ""}, {"D1_LAUNCHER_SERVERS", "this-pc"}}));
    const Pairs none = d1l::sessionEnvAdditions(true, false, "", "");
    EXPECT(none.size() == 6 && none[0].second.empty() && none[1].second.empty() && none[2].second.empty() && none[3].second.empty() && none[4].first == "D1_ITEMS_URL" && none[4].second.empty() &&
           none[5].first == "D1_LAUNCHER_SERVERS" && !none[5].second.empty());
}

void board() {
    d1l::NoticeBoard b;
    EXPECT(!b.get().present);
    EXPECT(!b.set({}));  // no change
    EXPECT(b.set({true, 5, "x"}) && b.get().message == "x");
    EXPECT(!b.set({true, 5, "x"}));
    EXPECT(b.set({}) && !b.get().present);
}

}  // namespace

int main() {
    address();
    parsing();
    limits();
    banner();
    expiry();
    fileContent();
    marks();
    envAdditions();
    board();
    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::puts("notice_tests: ok");
    return 0;
}
