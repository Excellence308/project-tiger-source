// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Project Tiger launcher - the maintenance notice the project's server serves (GET <origin>/api/notice), the pure parts (no Windows calls,
// unit tested): the address, the strict parse, the banner and countdown text, the file the emulator reads (D1_NOTICE_FILE), the names of
// the emulator's mark files, and a small thread-safe holder. The fetch is in destiny_main.cpp (update_win.h fetchSmallText, on a thread of
// its own, every 60 s). Nothing is cached across launcher restarts and any failure means "no notice": the tester never sees an error.
//
//   {"version": 1, "start": 1796000000, "message": "Servers restart for maintenance."}
//
// start is whole seconds since 1970 (UTC) or 0 (no time given). No notice: {"version": 1} or an empty message. The message is at most 200
// bytes of UTF-8 after trimming, one line, no control characters; a document that breaks a rule is dropped whole.
//
// The file for the emulator (written by destiny_main.cpp, content by noticeFileContent): three lines, each ending with "\n":
//   v1
//   <start as decimal seconds, or 0>
//   <message>
#pragma once

#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace d1l {

constexpr const char* kNoticePath = "/api/notice";
constexpr const char* kNoticeUrlEnv = "D1_NOTICE_URL";  // the full address (a test server)
constexpr const char* kNoNoticeEnv = "D1_NO_NOTICE";    // "1": nothing is fetched, nothing is shown
constexpr const char* kNoticeFileEnv = "D1_NOTICE_FILE";
constexpr const char* kLauncherServersEnv = "D1_LAUNCHER_SERVERS";  // "ours" or "this-pc"
constexpr const char* kMarkFileEnv = "D1_MARK_FILE";
constexpr const char* kReportRequestEnv = "D1_REPORT_REQUEST";  // the F10 panel's "Report a problem" request (report-request.json)
constexpr const char* kReportResultEnv = "D1_REPORT_RESULT";    // the launcher's answer to it (report-result.json)
constexpr const char* kItemsUrlEnv = "D1_ITEMS_URL";  // http://127.0.0.1:<port> of the relay client's items listener (hosted) or of this PC's item manager
constexpr int kNoticeTimeoutMs = 3000;
constexpr int kNoticePollSeconds = 60;
constexpr long long kNoticeStartMax = 99999999999LL;  // 11 digits: far beyond any real date, and the local-time arithmetic cannot overflow
constexpr std::size_t kNoticeMaxBytes = 4096;     // a larger answer is not ours
constexpr std::size_t kNoticeMessageMax = 200;    // bytes of UTF-8
constexpr long long kNoticeLingerSeconds = 300;   // the banner goes this long after the start time
constexpr std::size_t kMarkFileMaxBytes = 256 * 1024;  // a larger mark file is left out of a bug report

struct Notice {
    bool present = false;
    long long start = 0;  // unix seconds UTC, 0 = none given
    std::string message;
    bool operator==(const Notice& o) const { return present == o.present && start == o.start && message == o.message; }
    bool operator!=(const Notice& o) const { return !(*this == o); }
};

// <origin of releaseUrl>/api/notice ("" when releaseUrl has no usable origin). `override` (D1_NOTICE_URL), when not empty, is used as it is.
// The result must still pass update.h urlAllowed; "" when it does not.
std::string noticeUrl(std::string_view releaseUrl, std::string_view override);

// The document's notice. present == false (a "no notice") when the text is too large, not JSON, not an object, a rule is broken (version not 1,
// start not an integer >= 0, message too long or with a control character) or there is no message.
Notice parseNotice(std::string_view json);

// Whether the notice is still shown at `nowUnix`: present, and (start == 0 or nowUnix < start + 300 s).
bool noticeActive(const Notice& n, long long nowUnix);

// "in 12 min", "in 1 h 5 min", "in 2 d 3 h", "in less than a minute", "now" (start reached). Minutes round up.
std::string noticeCountdown(long long start, long long nowUnix);

// The banner line: the message, then when start > 0 " (<localTime>, <countdown>)" ("(now)" once it has begun). `localTime` is the start in the
// PC's local time as the caller formats it ("" leaves it out). "" when the notice is not active.
std::string noticeBannerText(const Notice& n, long long nowUnix, std::string_view localTime);

// The bytes of the file for the emulator: "v1\n<start>\n<message>\n". "" for a notice that is not active (the file is then removed).
std::string noticeFileContent(const Notice& n, long long nowUnix);

// marks-<UTC yyyymmdd-hhmmss>.tsv, the emulator's mark file for one session.
std::string markFileName(int year, int month, int day, int hour, int minute, int second);
bool isMarkFileName(std::string_view name);
// The newest (by name) of the mark file names in `names`; "" when there is none.
std::string newestMarkFile(const std::vector<std::string>& names);

// What the launcher adds to the session environment for the emulator, as name/value pairs in order. An empty value means "remove the variable
// from the block" (never set it empty): D1_NOTICE_FILE is dropped when the feature is off or `noticeFile` is unknown, D1_MARK_FILE when `markFile`
// is unknown; D1_REPORT_REQUEST and D1_REPORT_RESULT follow it, dropped the same way when `reportRequest` / `reportResult` is empty. D1_ITEMS_URL is always there: `itemsUrl` when given and not on Our servers, else removed (a value of the shell is not passed on).
// D1_LAUNCHER_SERVERS ("ours" or "this-pc") is always there and last.
std::vector<std::pair<std::string, std::string>> sessionEnvAdditions(bool hosted, bool noticeOff, std::string_view noticeFile, std::string_view markFile,
                                                                          std::string_view itemsUrl = {}, std::string_view reportRequest = {},
                                                                          std::string_view reportResult = {});

// The notice fetched last, set from a worker thread and read by the UI thread.
class NoticeBoard {
public:
    // True when the notice changed.
    bool set(const Notice& n) {
        std::lock_guard<std::mutex> g(mutex_);
        const bool changed = n != notice_;
        notice_ = n;
        return changed;
    }
    Notice get() const {
        std::lock_guard<std::mutex> g(mutex_);
        return notice_;
    }

private:
    mutable std::mutex mutex_;
    Notice notice_;
};

}  // namespace d1l
