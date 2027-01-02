// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Unit tests for the first-run setup logic (d1l/setup.h): dump-folder pick, paths.json merge, check lines.
// Uses empty stand-in files in a temporary folder; no game files. Run: build.ps1 -Test
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "d1l/json.h"
#include "d1l/setup.h"

namespace {
int failures = 0;
void expect(bool ok, const char* what, int line) {
    if (!ok) {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
        ++failures;
    }
}
#define EXPECT(cond) expect((cond), #cond, __LINE__)

namespace fs = std::filesystem;

void touch(const fs::path& p) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << "x";
}
void makeDump(const fs::path& dir) {
    touch(dir / "eboot.bin");
    touch(dir / "sce_sys" / "param.sfo");
}
// A synthetic param.sfo with the three text entries the pick reads (the public SFO layout), no game bytes.
void writeSfo(const fs::path& dir, const std::string& titleId, const std::string& category, const std::string& version = std::string()) {
    std::vector<std::pair<std::string, std::string>> rows = {{"CATEGORY", category}, {"TITLE_ID", titleId}};
    if (!version.empty()) rows.push_back({"VERSION", version});
    std::string keys, data, ents;
    const auto le = [](std::string& o, unsigned v, int n) { for (int i = 0; i < n; ++i) o += static_cast<char>((v >> (8 * i)) & 0xFF); };
    for (const auto& [k, v] : rows) {
        le(ents, static_cast<unsigned>(keys.size()), 2);
        le(ents, 0x0204, 2);
        le(ents, static_cast<unsigned>(v.size() + 1), 4);
        le(ents, static_cast<unsigned>(v.size() + 1), 4);
        le(ents, static_cast<unsigned>(data.size()), 4);
        keys += k + '\0';
        data += v + '\0';
    }
    std::string head("\0PSF", 4);
    le(head, 0x101, 4);
    le(head, static_cast<unsigned>(20 + ents.size()), 4);
    le(head, static_cast<unsigned>(20 + ents.size() + keys.size()), 4);
    le(head, static_cast<unsigned>(rows.size()), 4);
    fs::create_directories(dir / "sce_sys");
    std::ofstream(dir / "sce_sys" / "param.sfo", std::ios::binary) << head << ents << keys << data;
    touch(dir / "eboot.bin");
}
}  // namespace

int main() {
    using namespace d1l;
    const fs::path tmp = fs::temp_directory_path() / "d1l_setup_tests";
    fs::remove_all(tmp);
    fs::create_directories(tmp);

    // Tester mode: the release's own emulator next to the exe.
    EXPECT(!testerModeAt(tmp / "rel"));
    touch(tmp / "rel" / "bin" / "shadPS4" / "shadPS4.exe");
    EXPECT(testerModeAt(tmp / "rel"));
    EXPECT(!testerModeAt(fs::path()));
    const ReleasePaths rp = releasePaths("C:\\rel");
    EXPECT(rp.shadps4 == "C:/rel/bin/shadPS4" && rp.serverBin == "C:/rel/bin/servers");
    EXPECT(defaultDataRoot("D:\\appdata\\local") == "D:/appdata/local/ProjectTiger" && defaultDataRoot("").empty());

    // Dump pick: the CUSA00219 folder itself, or a parent with exactly one such child.
    makeDump(tmp / "a" / "CUSA00219");
    DumpPick p = pickDumpFolder(tmp / "a" / "CUSA00219");
    EXPECT(p.ok && p.folder == (tmp / "a" / "CUSA00219").generic_string());
    EXPECT(pickDumpFolder(tmp / "a" / "CUSA00219" / "sce_sys").folder == p.folder && p.ok);  // a folder inside the game's
    p = pickDumpFolder(tmp / "a");
    EXPECT(p.ok && p.folder == (tmp / "a" / "CUSA00219").generic_string());
    makeDump(tmp / "renamed");  // a folder with eboot.bin, whatever its name
    EXPECT(pickDumpFolder(tmp / "renamed").ok);
    // Another known region's folder (Europe, CUSA00568) is picked the same way; an unknown id is not a title folder.
    makeDump(tmp / "eu" / "CUSA00568");
    p = pickDumpFolder(tmp / "eu");
    EXPECT(p.ok && p.folder == (tmp / "eu" / "CUSA00568").generic_string());
    EXPECT(pickDumpFolder(tmp / "eu" / "CUSA00568").ok);
    makeDump(tmp / "unk" / "CUSA99999");
    p = pickDumpFolder(tmp / "unk");
    EXPECT(!p.ok && p.error.find("title folder") != std::string::npos);
    EXPECT(std::string(knownTitleRegion("CUSA00568")) == "EU" && std::string(knownTitleRegion("cusa00219")) == "US");
    EXPECT(knownTitleRegion("CUSA99999") == nullptr && knownTitleRegion("") == nullptr);
    EXPECT(titleIdFromParamSfoDetail("D:/g/CUSA00568/sce_sys/param.sfo (CUSA00568, update 01.33)") == "CUSA00568");
    EXPECT(titleIdFromParamSfoDetail("f (CUSA00568, update 01.33); split dump: ... Rename the update folder 'b' to 'a-UPDATE' (next to 'a'); nothing was renamed for you.") == "CUSA00568");
    EXPECT(titleIdFromParamSfoDetail("x (CUSA99999, update 01.33)").empty() && titleIdFromParamSfoDetail("no parens").empty());
    // Parent with none, with two, and an incomplete one.
    fs::create_directories(tmp / "empty");
    p = pickDumpFolder(tmp / "empty");
    EXPECT(!p.ok && !p.error.empty() && p.folder.empty());
    makeDump(tmp / "two" / "CUSA00219");
    fs::create_directories(tmp / "two" / "cusa00219x");
    EXPECT(pickDumpFolder(tmp / "two").ok);  // a different name is not a second match
    makeDump(tmp / "twin" / "CUSA00219");
    fs::create_directories(tmp / "twin" / "sub");
    EXPECT(pickDumpFolder(tmp / "twin").ok);
    touch(tmp / "noparam" / "CUSA00219" / "eboot.bin");
    p = pickDumpFolder(tmp / "noparam");
    EXPECT(!p.ok && p.error.find("param.sfo") != std::string::npos);
    touch(tmp / "noeboot" / "CUSA00219" / "sce_sys" / "param.sfo");
    p = pickDumpFolder(tmp / "noeboot" / "CUSA00219");
    EXPECT(!p.ok && p.error.find("eboot.bin") != std::string::npos);
    EXPECT(!pickDumpFolder(tmp / "does-not-exist").ok);
    EXPECT(!pickDumpFolder(fs::path()).ok);

    // Split dumps (base category gd + update category gp, as a console dump comes), both regions.
    for (const char* title : {"CUSA00219", "CUSA00568"}) {
        const fs::path root = tmp / "split" / title;
        for (const char* suffix : {"-UPDATE", "-patch"}) {
            const fs::path r = root / suffix;
            writeSfo(r / title, title, "gd");
            writeSfo(r / (std::string(title) + suffix), title, "gp");
            const std::string base = (r / title).generic_string(), upd = (r / (std::string(title) + suffix)).generic_string();
            // (b) the base, and its parent
            p = pickDumpFolder(r / title);
            EXPECT(p.ok && p.folder == base && p.update == upd && p.note.empty());
            p = pickDumpFolder(r);
            EXPECT(p.ok && p.folder == base && p.update == upd && p.note.empty());
            // (c) the update folder itself finds its base
            p = pickDumpFolder(r / (std::string(title) + suffix));
            EXPECT(p.ok && p.folder == base && p.update == upd && p.note.empty());
        }
    }
    // (d) a parent with one base and one update of any names: ok, with the exact rename, nothing renamed.
    writeSfo(tmp / "any" / "dumpA", "CUSA00568", "gd");
    writeSfo(tmp / "any" / "dumpB", "CUSA00568", "gp");
    p = pickDumpFolder(tmp / "any");
    EXPECT(p.ok && p.folder == (tmp / "any" / "dumpA").generic_string() && p.update == (tmp / "any" / "dumpB").generic_string());
    EXPECT(p.note.find("Rename it to 'dumpA-UPDATE'") != std::string::npos && p.note.find("nothing was renamed") != std::string::npos);
    EXPECT(fs::exists(tmp / "any" / "dumpA") && fs::exists(tmp / "any" / "dumpB") && !fs::exists(tmp / "any" / "dumpA-UPDATE"));
    p = pickDumpFolder(tmp / "any" / "dumpB");  // the update given: its only same-title base
    EXPECT(p.ok && p.folder == (tmp / "any" / "dumpA").generic_string());
    // Where the update may be, beside a base named otherwise than <base>-UPDATE (a tester's two folders each in a parent of their own).
    {
        const std::string T = "CUSA00219";
        const std::string kNone = "This is the 1.00 base game. The 1.33 update was not found next to it.";
        // 1. one parent, the name rule
        writeSfo(tmp / "lay1" / "CUSA00219-app", T, "gd", "01.00");
        writeSfo(tmp / "lay1" / "CUSA00219-app-UPDATE", T, "gp");
        p = pickDumpFolderNearby(tmp / "lay1" / "CUSA00219-app");
        EXPECT(p.ok && p.update == (tmp / "lay1" / "CUSA00219-app-UPDATE").generic_string() && p.note.empty() && p.warning.empty());
        // 2. one parent, other names (sibling fallback by title and category)
        writeSfo(tmp / "lay2" / "CUSA00219-app", T, "gd", "01.00");
        writeSfo(tmp / "lay2" / "CUSA00219-patch", T, "gp");
        p = pickDumpFolderNearby(tmp / "lay2" / "CUSA00219-app");
        EXPECT(p.ok && p.update == (tmp / "lay2" / "CUSA00219-patch").generic_string() && p.warning.empty());
        // 2b. a <base>-patch alone is the update; with both <base>-patch and <base>-UPDATE, -UPDATE wins (the emulator probes it first), whatever the listing order
        writeSfo(tmp / "lay2b" / "CUSA00219-app", T, "gd", "01.00");
        writeSfo(tmp / "lay2b" / "CUSA00219-app-patch", T, "gp");
        p = pickDumpFolder(tmp / "lay2b" / "CUSA00219-app");
        EXPECT(p.ok && p.update == (tmp / "lay2b" / "CUSA00219-app-patch").generic_string());
        writeSfo(tmp / "lay2b" / "CUSA00219-app-UPDATE", T, "gp");
        for (const fs::path& given : {tmp / "lay2b" / "CUSA00219-app"}) {
            p = pickDumpFolder(given);
            EXPECT(p.ok && p.update == (tmp / "lay2b" / "CUSA00219-app-UPDATE").generic_string());
        }
        // 3. each in its own parent under one grandparent: found, with the exact move to ask for; nothing moved
        writeSfo(tmp / "lay3" / "parentA" / "CUSA00219-app", T, "gd", "01.00");
        writeSfo(tmp / "lay3" / "parentB" / "CUSA00219-patch", T, "gp");
        p = pickDumpFolderNearby(tmp / "lay3" / "parentA" / "CUSA00219-app");
        EXPECT(p.ok && p.folder == (tmp / "lay3" / "parentA" / "CUSA00219-app").generic_string());
        EXPECT(p.update.empty());  // not beside the base: the emulator would not use it
        EXPECT(p.warning.find((tmp / "lay3" / "parentB" / "CUSA00219-patch").generic_string()) != std::string::npos);
        // the cheap pick (what the draw code calls every frame) does not search: no update, no warning
        p = pickDumpFolder(tmp / "lay3" / "parentA" / "CUSA00219-app");
        EXPECT(p.ok && p.update.empty() && p.warning.empty());
        p = pickDumpFolderText(tmp.generic_string() + "/lay3/parentA/CUSA00219-app");
        EXPECT(p.ok && p.update.empty() && p.warning.empty());
        p = pickDumpFolderTextNearby("\"" + tmp.generic_string() + "/lay3/parentA/CUSA00219-app\"");
        EXPECT(p.ok && p.update.empty() && !p.warning.empty());
        p = pickDumpFolderNearby(tmp / "lay3" / "parentA" / "CUSA00219-app");
        EXPECT(p.note.empty() && p.warning.find("is not next to") != std::string::npos);
        EXPECT(p.warning.find("CUSA00219-app-UPDATE") != std::string::npos && p.warning.find("nothing was moved") != std::string::npos);
        EXPECT(fs::exists(tmp / "lay3" / "parentB" / "CUSA00219-patch") && !fs::exists(tmp / "lay3" / "parentA" / "CUSA00219-app-UPDATE"));
        // 3b. the update is a direct child of the grandparent's other branch's folder
        writeSfo(tmp / "lay3b" / "parentA" / "CUSA00219-app", T, "gd", "01.00");
        writeSfo(tmp / "lay3b" / "CUSA00219-patch", T, "gp");
        p = pickDumpFolderNearby(tmp / "lay3b" / "parentA" / "CUSA00219-app");
        EXPECT(p.ok && p.update.empty() && p.warning.find("lay3b/CUSA00219-patch") != std::string::npos);
        // 3c. another title, or a base (gd), nearby is not an update: the "not found" message
        writeSfo(tmp / "lay3c" / "parentA" / "CUSA00219-app", T, "gd", "01.00");
        writeSfo(tmp / "lay3c" / "parentB" / "other-patch", "CUSA00568", "gp");
        writeSfo(tmp / "lay3c" / "parentC" / "other-base", T, "gd");
        p = pickDumpFolderNearby(tmp / "lay3c" / "parentA" / "CUSA00219-app");
        EXPECT(p.ok && p.update.empty() && p.warning.find(kNone) == 0);
        // 4. two candidates: none is offered, the count is said
        writeSfo(tmp / "lay4" / "parentA" / "CUSA00219-app", T, "gd", "01.00");
        writeSfo(tmp / "lay4" / "parentB" / "x", T, "gp");
        writeSfo(tmp / "lay4" / "y", T, "gp");
        p = pickDumpFolderNearby(tmp / "lay4" / "parentA" / "CUSA00219-app");
        EXPECT(p.ok && p.update.empty() && p.warning.find("2 update folders") != std::string::npos);
        // 5. nothing anywhere: a 1.00 base says so, a merged 1.33 base (or an unknown version) does not
        writeSfo(tmp / "lay5" / "g" / "base", T, "gd", "01.00");
        p = pickDumpFolderNearby(tmp / "lay5" / "g" / "base");
        EXPECT(p.ok && p.update.empty() && p.warning.find(kNone) == 0 && p.warning.find("nothing was moved") != std::string::npos);
        writeSfo(tmp / "lay5b" / "g" / "base", T, "gd", "01.33");
        p = pickDumpFolderNearby(tmp / "lay5b" / "g" / "base");
        EXPECT(p.ok && p.update.empty() && p.warning.empty());
        writeSfo(tmp / "lay5c" / "g" / "base", T, "gd");
        EXPECT(pickDumpFolderNearby(tmp / "lay5c" / "g" / "base").warning.empty());
        // 6. the bound: a grandparent of 230 folders is not read past 200 (the update sits among the last), and the pick still works
        writeSfo(tmp / "lay6" / "parentA" / "CUSA00219-app", T, "gd", "01.00");
        for (int i = 0; i < 230; ++i) fs::create_directories(tmp / "lay6" / ("d" + std::to_string(1000 + i)));
        p = pickDumpFolderNearby(tmp / "lay6" / "parentA" / "CUSA00219-app");
        EXPECT(p.ok && p.update.empty() && p.warning.find("only partly searched") != std::string::npos);
        EXPECT(p.warning.find("This is the 1.00 base game. The 1.33 update was not found next to it, and the folders around it were only partly searched (too many to check). Put the 1.33 update folder in the same folder as 'CUSA00219-app' and name it 'CUSA00219-app-UPDATE'.") == 0);
        NearbyStats st6;
        nearbyDumps(tmp / "lay6" / "parentA" / "CUSA00219-app", T, "gp", &st6);
        EXPECT(st6.capped && st6.folders <= 200);
            // 7. a base that is already 01.33 (merged) with a stray update nearby: nothing to say
        writeSfo(tmp / "lay7" / "parentA" / "base", T, "gd", "01.33");
        writeSfo(tmp / "lay7" / "parentB" / "stray", T, "gp");
        p = pickDumpFolderNearby(tmp / "lay7" / "parentA" / "base");
        EXPECT(p.ok && p.update.empty() && p.warning.empty());
        // 8. a base with no distinct grandparent (a drive root) searches nothing
        NearbyStats st;
        EXPECT(nearbyDumps(fs::path("C:/CUSA00219-app"), T, "gp", &st).empty() && st.entries == 0 && st.folders == 0 && !st.capped);
        // 9. one crowded neighbour does not starve the others, whatever order the folders come in
        writeSfo(tmp / "lay9" / "parentA" / "CUSA00219-app", T, "gd", "01.00");
        for (int i = 0; i < 100; ++i) fs::create_directories(tmp / "lay9" / "a-crowd" / ("s" + std::to_string(1000 + i)));
        for (int i = 0; i < 100; ++i) fs::create_directories(tmp / "lay9" / "z-crowd" / ("s" + std::to_string(1000 + i)));
        writeSfo(tmp / "lay9" / "m-quiet" / "CUSA00219-patch", T, "gp");
        p = pickDumpFolderNearby(tmp / "lay9" / "parentA" / "CUSA00219-app");
        EXPECT(p.ok && p.warning.find("lay9/m-quiet/CUSA00219-patch") != std::string::npos);
        // 10. the entry cap counts files too (a neighbour full of files is not read to the end)
        writeSfo(tmp / "lay10" / "parentA" / "CUSA00219-app", T, "gd", "01.00");
        for (int i = 0; i < 2100; ++i) touch(tmp / "lay10" / ("f" + std::to_string(i) + ".bin"));
        p = pickDumpFolderNearby(tmp / "lay10" / "parentA" / "CUSA00219-app");
        EXPECT(p.ok && p.update.empty() && p.warning.find("only partly searched") != std::string::npos);
        EXPECT(nearbyDumps(tmp / "lay10" / "parentA" / "CUSA00219-app", T, "gp", &st).empty() && st.capped && st.entries <= 2000);
        // 13. a neighbour with many plain files is not "too many folders to check"; one with more than 32 folders is
        writeSfo(tmp / "lay13" / "parentA" / "CUSA00219-app", T, "gd", "01.00");
        for (int i = 0; i < 100; ++i) touch(tmp / "lay13" / "files" / ("f" + std::to_string(i) + ".bin"));
        EXPECT(nearbyDumps(tmp / "lay13" / "parentA" / "CUSA00219-app", T, "gp", &st).empty() && !st.capped);
        p = pickDumpFolderNearby(tmp / "lay13" / "parentA" / "CUSA00219-app");
        EXPECT(p.warning.find(kNone) == 0 && p.warning.find("partly") == std::string::npos);
        for (int i = 0; i < 40; ++i) fs::create_directories(tmp / "lay13" / "many" / ("s" + std::to_string(1000 + i)));
        nearbyDumps(tmp / "lay13" / "parentA" / "CUSA00219-app", T, "gp", &st);
        EXPECT(st.capped);
        // 14. the wall-clock budget: no time, no search (capped), whatever is there
        EXPECT(!nearbyDumps(tmp / "lay3" / "parentA" / "CUSA00219-app", T, "gp", &st, 2000).empty());
        EXPECT(nearbyDumps(tmp / "lay3" / "parentA" / "CUSA00219-app", T, "gp", &st, 0).empty() && st.capped && st.entries == 0);
        // 15. a param.sfo over 1 MiB is not read
        writeSfo(tmp / "lay15" / "parentA" / "CUSA00219-app", T, "gd", "01.00");
        writeSfo(tmp / "lay15" / "parentB" / "big", T, "gp");
        EXPECT(nearbyDumps(tmp / "lay15" / "parentA" / "CUSA00219-app", T, "gp").size() == 1);
        { std::ofstream(tmp / "lay15" / "parentB" / "big" / "sce_sys" / "param.sfo", std::ios::binary | std::ios::app) << std::string((1u << 20) + 16, 'x'); }
        EXPECT(nearbyDumps(tmp / "lay15" / "parentA" / "CUSA00219-app", T, "gp").empty());
        // 16. the mirror's base must have its files (eboot.bin and param.sfo), like a base picked by hand
        writeSfo(tmp / "lay16" / "parentA" / "CUSA00219-app", T, "gd", "01.00");
        fs::remove(tmp / "lay16" / "parentA" / "CUSA00219-app" / "eboot.bin");
        writeSfo(tmp / "lay16" / "parentB" / "CUSA00219-patch", T, "gp");
        p = pickDumpFolderNearby(tmp / "lay16" / "parentB" / "CUSA00219-patch");
        EXPECT(!p.ok && p.error.find("base folder was not found") != std::string::npos);
        // 11. the mirror: the update picked, its base in another parent
        writeSfo(tmp / "lay11" / "parentA" / "CUSA00219-app", T, "gd", "01.00");
        writeSfo(tmp / "lay11" / "parentB" / "CUSA00219-patch", T, "gp");
        p = pickDumpFolder(tmp / "lay11" / "parentB" / "CUSA00219-patch");
        EXPECT(!p.ok && p.error.find("base folder was not found") != std::string::npos);  // the cheap pick: as before
        p = pickDumpFolderNearby(tmp / "lay11" / "parentB" / "CUSA00219-patch");
        EXPECT(p.ok && p.folder == (tmp / "lay11" / "parentA" / "CUSA00219-app").generic_string() && p.update.empty());
        EXPECT(p.warning.find("CUSA00219-app-UPDATE") != std::string::npos && p.warning.find("nothing was moved") != std::string::npos);
        writeSfo(tmp / "lay11" / "parentC" / "other-app", T, "gd", "01.00");
        p = pickDumpFolderNearby(tmp / "lay11" / "parentB" / "CUSA00219-patch");
        EXPECT(!p.ok && p.error.find("2 base folders") != std::string::npos);
        writeSfo(tmp / "lay12" / "parentB" / "CUSA00219-patch", T, "gp");
        p = pickDumpFolderNearby(tmp / "lay12" / "parentB" / "CUSA00219-patch");
        EXPECT(!p.ok && p.error.find("base folder was not found") != std::string::npos);
    }
    // An update with no base beside it, two updates, and different titles are not a pair.
    writeSfo(tmp / "lone" / "CUSA00568-UPDATE", "CUSA00568", "gp");
    p = pickDumpFolder(tmp / "lone" / "CUSA00568-UPDATE");
    EXPECT(!p.ok && p.error.find("base folder was not found") != std::string::npos);
    writeSfo(tmp / "two2" / "a", "CUSA00568", "gd");
    writeSfo(tmp / "two2" / "b", "CUSA00568", "gp");
    writeSfo(tmp / "two2" / "c", "CUSA00568", "gp");
    EXPECT(!pickDumpFolder(tmp / "two2").ok);
    writeSfo(tmp / "mixed" / "a", "CUSA00219", "gd");
    writeSfo(tmp / "mixed" / "b", "CUSA00568", "gp");
    EXPECT(!pickDumpFolder(tmp / "mixed").ok);
    // A merged dump (one folder, category gd) has no update.
    writeSfo(tmp / "merged" / "CUSA00219", "CUSA00219", "gd");
    p = pickDumpFolder(tmp / "merged");
    EXPECT(p.ok && p.update.empty() && p.note.empty());

    // Non-ASCII folders come back as UTF-8, whatever the ANSI code page (u-umlaut = C3 BC, e-acute = C3 A9).
    const fs::path uml = tmp / pathFromUtf8("J\xC3\xBCrgen") / "CUSA00219";
    makeDump(uml);
    p = pickDumpFolder(uml.parent_path());
    EXPECT(p.ok && p.folder.find("J\xC3\xBCrgen/CUSA00219") != std::string::npos);
    EXPECT(pickDumpFolder(pathFromUtf8(p.folder)).ok);  // and round-trips
    const ReleasePaths jose = releasePaths(pathFromUtf8("C:\\Jos\xC3\xA9"));
    EXPECT(jose.shadps4 == "C:/Jos\xC3\xA9/bin/shadPS4" && jose.serverBin == "C:/Jos\xC3\xA9/bin/servers");
    EXPECT(defaultDataRoot("D:\\Jos\xC3\xA9") == "D:/Jos\xC3\xA9/ProjectTiger");
    // Characters no ANSI code page here can hold (Japanese "nihon"): a dump inside, a sibling beside it, and an
    // incomplete dump must neither throw nor garble.
    const std::string nihon = "\xE6\x97\xA5\xE6\x9C\xAC";
    makeDump(tmp / "cjk" / pathFromUtf8(nihon) / "CUSA00219");
    fs::create_directories(tmp / "cjk2" / pathFromUtf8(nihon));
    makeDump(tmp / "cjk2" / "CUSA00219");
    p = pickDumpFolder(tmp / "cjk" / pathFromUtf8(nihon));
    EXPECT(p.ok && p.folder.find(nihon + "/CUSA00219") != std::string::npos);
    EXPECT(pickDumpFolder(tmp / "cjk2").ok);  // scanning a parent whose other child has such a name
    touch(tmp / "cjk3" / pathFromUtf8(nihon) / "CUSA00219" / "eboot.bin");
    p = pickDumpFolder(tmp / "cjk3" / pathFromUtf8(nihon));
    EXPECT(!p.ok && p.error.find(nihon) != std::string::npos);

    // paths.json: new file, and a merge that keeps other keys and their order.
    std::string out, err;
    EXPECT(mergePathsJson("", "D:/data", "E:/CUSA00219", "C:/rel/bin/shadPS4", "C:/rel/bin/servers", out, err));
    Json j;
    EXPECT(Json::parse(out, j, err));
    EXPECT(j.find("root")->asString() == "D:/data" && j.find("game")->asString() == "E:/CUSA00219");
    EXPECT(j.find("shadps4")->asString() == "C:/rel/bin/shadPS4" && j.find("server_bin")->asString() == "C:/rel/bin/servers");
    EXPECT(mergePathsJson("{\"keep\":\"me\",\"root\":\"old\",\"n\":3}", "D:/data", "g", "s", "b", out, err));
    EXPECT(Json::parse(out, j, err));
    EXPECT(j.find("keep")->asString() == "me" && j.find("n")->asInt() == 3 && j.find("root")->asString() == "D:/data");
    EXPECT(j.members().front().first == "keep");
    EXPECT(mergePathsJson("\xEF\xBB\xBF{\"keep\":1}", "r", "g", "s", "b", out, err) && out.find("keep") != std::string::npos);
    // After an update or a move the release's own two paths are pointed at the running release; other keys stay, absent keys are not added.
    {
        const char* stale = "{\"root\":\"D:/data\",\"game\":\"E:/g\",\"shadps4\":\"C:/old/bin/shadPS4\",\"server_bin\":\"C:/old/bin/servers\",\"keep\":7}";
        EXPECT(refreshReleasePathsJson(stale, "C:/new/bin/shadPS4", "C:/new/bin/servers", out));
        EXPECT(Json::parse(out, j, err));
        EXPECT(j.find("shadps4")->asString() == "C:/new/bin/shadPS4" && j.find("server_bin")->asString() == "C:/new/bin/servers");
        EXPECT(j.find("root")->asString() == "D:/data" && j.find("game")->asString() == "E:/g" && j.find("keep")->asInt() == 7);
        const std::string current = out;
        EXPECT(!refreshReleasePathsJson(current, "C:/new/bin/shadPS4", "C:/new/bin/servers", out));  // already current: nothing to write
        EXPECT(!refreshReleasePathsJson("{\"root\":\"D:/data\"}", "C:/new/bin/shadPS4", "C:/new/bin/servers", out));  // keys it never had stay absent
        EXPECT(refreshReleasePathsJson("{\"server_bin\":\"C:/old/bin/servers\"}", "C:/new/bin/shadPS4", "C:/new/bin/servers", out));
        EXPECT(Json::parse(out, j, err) && j.find("shadps4") == nullptr && j.find("server_bin")->asString() == "C:/new/bin/servers");
        EXPECT(!refreshReleasePathsJson("", "a", "b", out) && !refreshReleasePathsJson("{\"a\":", "a", "b", out) && !refreshReleasePathsJson("[1]", "a", "b", out));
    }
    // A damaged or foreign file is left alone.
    EXPECT(!mergePathsJson("{\"a\":", "r", "g", "s", "b", out, err) && !err.empty());
    EXPECT(!mergePathsJson("[1,2]", "r", "g", "s", "b", out, err));
    // Backslashes in a value survive as valid JSON.
    EXPECT(mergePathsJson("", "D:\\data", "g", "s", "b", out, err) && Json::parse(out, j, err) && j.find("root")->asString() == "D:\\data");

    // Check lines.
    CheckResult c;
    EXPECT(parseCheckLine("{\"check\":\"game\",\"ok\":false,\"detail\":\"no eboot\",\"fix\":\"pick the folder\"}\r", c));
    EXPECT(c.id == "game" && !c.ok && c.detail == "no eboot" && c.fix == "pick the folder");
    EXPECT(parseCheckLine("  {\"check\":\"pwsh\",\"ok\":true}", c) && c.ok && c.detail.empty() && c.fix.empty());
    EXPECT(!parseCheckLine("", c) && !parseCheckLine("hello", c) && !parseCheckLine("{not json", c));
    EXPECT(!parseCheckLine("{\"ok\":true}", c) && !parseCheckLine("{\"check\":\"x\"}", c) && !parseCheckLine("{\"check\":\"x\",\"ok\":\"yes\"}", c));
    const std::string sample =
        "WARNING: something\n"
        "{\"check\":\"pwsh\",\"ok\":true,\"detail\":\"7.4\",\"fix\":\"\"}\r\n"
        "\n"
        "{\"check\":\"manifest\",\"ok\":false,\"detail\":\"missing\",\"fix\":\"Prepare game data\"}\n"
        "{\"check\":\"network\",\"ok\":false,\"detail\":\"no adapter\",\"fix\":\"run setup\"}";  // no trailing newline
    const auto checks = parseCheckOutput(sample);
    EXPECT(checks.size() == 3 && checks[0].id == "pwsh" && checks[2].id == "network");
    EXPECT(!allChecksPassed(checks, 0) && !allChecksPassed(checks, 1));
    EXPECT(checkFailed(checks, "manifest") && !checkFailed(checks, "pwsh") && !checkFailed(checks, "absent"));
    EXPECT(allChecksPassed(parseCheckOutput("{\"check\":\"a\",\"ok\":true}\n{\"check\":\"b\",\"ok\":true}\n"), 0));
    EXPECT(!allChecksPassed(parseCheckOutput("{\"check\":\"a\",\"ok\":true}\n"), 1));  // the exit code counts too
    EXPECT(!allChecksPassed({}, 0));                                                       // no output is not a pass
    EXPECT(allChecksPassed({{"pwsh", true, "", ""}, {"sku_config", false, "x", "y"}}, 0));  // the sku_config warning alone is still ready
    EXPECT(!allChecksPassed({{"pwsh", false, "", ""}, {"sku_config", false, "x", "y"}}, 0));
    EXPECT(hasWarning({{"pwsh", true, "", ""}, {"sku_config", false, "x", "y"}}));
    EXPECT(!hasWarning({{"pwsh", true, "", ""}, {"sku_config", true, "x", ""}}));         // a passing row is no warning
    EXPECT(!hasWarning({{"emulator_config", false, "x", "y"}}) && !hasWarning({}));       // emulator_config stays as it is
    EXPECT(plainProblem("sku_config").find("Binary") != std::string::npos);
    EXPECT(describeCheck(checks[1]).find("Fix: Prepare game data") != std::string::npos);
    EXPECT(describeCheck(checks[0]).find("Fix") == std::string::npos);

    // Offers.
    Offers o = offersFor(checks, true);
    EXPECT(o.prepareData && o.network && !o.installPwsh);
    o = offersFor(parseCheckOutput("{\"check\":\"network\",\"ok\":false}"), true);
    EXPECT(!o.prepareData && o.network);
    o = offersFor({}, false);
    EXPECT(o.installPwsh && !o.prepareData && !o.network);
    o = offersFor(parseCheckOutput("{\"check\":\"pwsh\",\"ok\":false}"), true);
    EXPECT(o.installPwsh);
    EXPECT(std::string(kInstallPwshCommand) == "winget install --id Microsoft.PowerShell");

    // Newer check ids: eboot_elf is fixed by "Prepare game data" too; an unknown id is a plain row with no offer.
    o = offersFor(parseCheckOutput("{\"check\":\"eboot_elf\",\"ok\":false,\"detail\":\"d\",\"fix\":\"f\"}\n{\"check\":\"manifest\",\"ok\":true}"), true);
    EXPECT(o.prepareData && !o.network && !o.installPwsh);
    o = offersFor(parseCheckOutput("{\"check\":\"future_check\",\"ok\":false,\"detail\":\"d\",\"fix\":\"f\"}"), true);
    EXPECT(!o.prepareData && !o.network && !o.installPwsh);
    EXPECT(describeCheck(parseCheckOutput("{\"check\":\"future_check\",\"ok\":false,\"detail\":\"d\",\"fix\":\"f\"}")[0]).find("future_check") != std::string::npos);
    o = offersFor(parseCheckOutput("{\"check\":\"eboot_elf\",\"ok\":true}"), true);
    EXPECT(!o.prepareData);

    // The Setup screen's plain labels; an unknown id is shown as is; passed count.
    EXPECT(plainCheckLabel("pwsh") == "PowerShell 7" && plainCheckLabel("param_sfo") == "Game info (param.sfo)");
    EXPECT(plainCheckLabel("eboot_elf") == "Server executable image" && plainCheckLabel("network") == "Network");
    EXPECT(plainCheckLabel("future_check") == "future_check" && plainCheckLabel("").empty());
    EXPECT(passedCount(checks) == 1 && passedCount({}) == 0);

    // Input cleaning, relative paths, a nested CUSA folder, and script output that is not UTF-8.
    EXPECT(cleanPathInput("  \"D:/dumps/x\"  ") == "D:/dumps/x" && cleanPathInput("\"\"") .empty() && cleanPathInput("a b") == "a b");
    EXPECT(isValidUtf8("plain \xE2\x9C\x93") && !isValidUtf8("caf\xE9") && !isValidUtf8("\xE2\x9C") && !isValidUtf8("\xC0\x80"));
    makeDump(tmp / "slash" / "CUSA00219");
    EXPECT(pickDumpFolder((tmp / "slash" / "CUSA00219").string() + "/").ok);
    EXPECT(pickDumpFolder((tmp / "slash").string() + "/").ok);
    EXPECT(pickDumpFolderText("  \"" + (tmp / "slash" / "CUSA00219").string() + "\"  ").ok);
    EXPECT(pickDumpFolderText("\"" + (tmp / "slash").string() + "\"").folder == (tmp / "slash" / "CUSA00219").generic_string());
    EXPECT(!pickDumpFolderText("").ok && !pickDumpFolderText("   ").ok);
    p = pickDumpFolderText("dumps/CUSA00219");
    EXPECT(!p.ok && p.error.find("full path") != std::string::npos);
    EXPECT(!pickDumpFolder("CUSA00219").ok);
    makeDump(tmp / "nest" / "CUSA00219" / "CUSA00219");
    p = pickDumpFolder(tmp / "nest" / "CUSA00219");
    EXPECT(p.ok && p.folder == (tmp / "nest" / "CUSA00219" / "CUSA00219").generic_string());
    EXPECT(pickDumpFolder(tmp / "nest").ok);
    // BOM on the first line, noise in front of the object on a line, a non-bool ok.
    EXPECT(parseCheckOutput("\xEF\xBB\xBF{\"check\":\"pwsh\",\"ok\":true}\n{\"check\":\"game\",\"ok\":true}\n").size() == 2);
    EXPECT(parseCheckOutput("log: {\"check\":\"pwsh\",\"ok\":true}\n").empty());
    EXPECT(parseCheckOutput("{\"check\":\"pwsh\",\"ok\":1}\n{\"check\":\"game\",\"ok\":null}\n{\"check\":\"x\",\"ok\":true} trailing\n").empty());

    // Text for the results box (an EDIT control) gets CRLF line ends.
    EXPECT(toCrlf("") == "");
    EXPECT(toCrlf("a\nb") == "a\r\nb");
    EXPECT(toCrlf("a\r\nb\r\n") == "a\r\nb\r\n");
    EXPECT(toCrlf("a\n\nb\rc\n") == "a\r\n\r\nb\r\nc\r\n");
    EXPECT(toCrlf("one line") == "one line");

    // What stops a start: any failed check but emulator_config.
    {
        std::vector<CheckResult> rs = {{"pwsh", true, "ok", ""}, {"emulator_config", false, "differs", "start once"}};
        EXPECT(blockingChecksText(rs).empty());
        rs.push_back({"network", false, "no block rule", "Set up network"});
        const std::string text = blockingChecksText(rs);
        EXPECT(text.find("network") != std::string::npos && text.find("Set up network") != std::string::npos);
        EXPECT(text.find("emulator_config") == std::string::npos && text.find("pwsh") == std::string::npos);
        rs.push_back({"manifest", false, "missing", ""});
        EXPECT(blockingChecksText(rs).find("manifest") != std::string::npos);
    }

    // Commands.
    EXPECT(setupCheckCommand("pwsh.exe", "C:/my repo/tools/ps4_setup/d1-tester-setup.ps1").line() ==
           "pwsh.exe -NoProfile -ExecutionPolicy Bypass -File \"C:/my repo/tools/ps4_setup/d1-tester-setup.ps1\" -Json");
    EXPECT(setupMakeManifestCommand("pwsh.exe", "s.ps1").line() == "pwsh.exe -NoProfile -ExecutionPolicy Bypass -File s.ps1 -MakeManifest");
    EXPECT(setupRenameUpdateCommand("pwsh.exe", "s.ps1").line() == "pwsh.exe -NoProfile -ExecutionPolicy Bypass -File s.ps1 -RenameUpdate");


    // Finding the dump: the script's one JSON object, noise before it, nothing usable.
    {
        FindResult r;
        const std::string line =
            "{\"candidates\":[{\"path\":\"D:\\\\g\\\\CUSA00219\",\"title_id\":\"CUSA00219\",\"version\":\"01.33\",\"region\":\"US\",\"supported\":true,\"reason\":\"\"},"
            "{\"path\":\"E:\\\\eu\",\"title_id\":\"CUSA00568\",\"version\":\"01.33\",\"region\":\"Europe/Germany\",\"supported\":false,\"reason\":\"this dump is CUSA00568\"}],"
            "\"searched\":[\"D:\\\\\",\"E:\\\\\"],\"timed_out\":true}";
        EXPECT(parseFindGame("some noise\r\n" + line + "\r\n", r));
        EXPECT(r.candidates.size() == 2 && r.timedOut && r.searched.size() == 2);
        EXPECT(r.candidates[0].path == "D:\\g\\CUSA00219" && r.candidates[0].supported && r.candidates[0].version == "01.33" && r.candidates[0].reason.empty());
        EXPECT(!r.candidates[1].supported && r.candidates[1].region == "Europe/Germany" && r.candidates[1].reason.find("CUSA00568") != std::string::npos);
        EXPECT(supportedCandidates(r).size() == 1 && supportedCandidates(r)[0].titleId == "CUSA00219");
        FindResult e;
        EXPECT(parseFindGame("{\"candidates\":[],\"searched\":[],\"timed_out\":false}", e) && e.candidates.empty() && !e.timedOut);
        EXPECT(!parseFindGame("", e) && !parseFindGame("no json\n{\"check\":\"pwsh\",\"ok\":true}\n", e) && !parseFindGame("{broken", e));
        // "supported": null is a dump that was not hashed (time limit): usable, not supported
        FindResult nul;
        EXPECT(parseFindGame("{\"candidates\":[{\"path\":\"p\",\"title_id\":\"CUSA00219\",\"supported\":null,\"reason\":\"not verified (time limit)\"},"
                             "{\"path\":\"q\",\"supported\":false},{\"path\":\"r\",\"supported\":true}],\"timed_out\":true}", nul));
        EXPECT(nul.candidates.size() == 3 && !nul.candidates[0].supported && nul.candidates[0].unverified && nul.candidates[0].usable());
        EXPECT(nul.candidates[0].reason == "not verified (time limit)");
        EXPECT(!nul.candidates[1].unverified && !nul.candidates[1].usable() && nul.candidates[2].supported && !nul.candidates[2].unverified);
        EXPECT(supportedCandidates(nul).size() == 2 && supportedCandidates(nul)[0].path == "p");
        // an entry without a path is dropped, a non-bool supported is not supported
        FindResult odd;
        EXPECT(parseFindGame("{\"candidates\":[{\"title_id\":\"X\"},{\"path\":\"p\",\"supported\":1}],\"timed_out\":false}", odd) && odd.candidates.size() == 1 && !odd.candidates[0].supported);
        EXPECT(setupFindGameCommand("pwsh.exe", "s.ps1").line() == "pwsh.exe -NoProfile -ExecutionPolicy Bypass -File s.ps1 -FindGame -Json");
    }

    // The one next step, from the failed checks: PowerShell, dump, game data, network, release files, then Play.
    {
        const auto all = [](std::initializer_list<const char*> failing) {
            std::vector<CheckResult> v;
            for (const char* id : {"pwsh", "game", "eboot_pin", "param_sfo", "packages", "manifest", "eboot_elf", "emulator", "emulator_config", "servers", "network"}) {
                bool bad = false;
                for (const char* f : failing) bad = bad || std::string(f) == id;
                v.push_back({id, !bad, "d", ""});
            }
            return v;
        };
        EXPECT(nextStepFor({}, true) == NextStep::Unknown);
        EXPECT(nextStepFor({}, false) == NextStep::InstallPowerShell);
        EXPECT(nextStepFor(all({}), true) == NextStep::Play);
        EXPECT(nextStepFor(all({"pwsh", "game", "network"}), true) == NextStep::InstallPowerShell);
        EXPECT(nextStepFor(all({"game", "eboot_pin", "param_sfo", "packages", "manifest", "eboot_elf", "network"}), true) == NextStep::FindGame);
        EXPECT(nextStepFor(all({"eboot_pin"}), true) == NextStep::FindGame);   // a wrong-build dump: look again
        EXPECT(nextStepFor(all({"manifest", "network"}), true) == NextStep::PrepareData);
        EXPECT(nextStepFor(all({"eboot_elf"}), true) == NextStep::PrepareData);
        EXPECT(nextStepFor(all({"network"}), true) == NextStep::SetupNetwork);
        EXPECT(nextStepFor(all({"emulator"}), true) == NextStep::FixRelease);
        EXPECT(nextStepFor(all({"servers", "network"}), true) == NextStep::SetupNetwork);  // the network first, as the order says
        EXPECT(nextStepFor(all({"emulator_config"}), true) == NextStep::Play);            // a session start writes it
        EXPECT(nextStepFor(all({"sku_config"}), true) == NextStep::Play);                 // a warning, never a stop
        EXPECT(blockingChecksText({{"sku_config", false, "x", "y"}}).empty());
        EXPECT(nextStepFor({{"future_check", false, "", ""}}, true) == NextStep::FixRelease);
        EXPECT(nextStepLabel(NextStep::FindGame) == "Find your game" && nextStepLabel(NextStep::PrepareData) == "Prepare game data");
        EXPECT(nextStepLabel(NextStep::SetupNetwork) == "Set up the network (needs admin once)" && nextStepLabel(NextStep::Play) == "Play");
        EXPECT(!nextStepHint(NextStep::FindGame).empty() && !nextStepHint(NextStep::Unknown).empty());
    }

    // What fixes a failed check, and the plain sentence for it.
    EXPECT(fixActionFor("pwsh") == FixAction::InstallPowerShell && fixActionFor("game") == FixAction::FindGame);
    EXPECT(fixActionFor("manifest") == FixAction::PrepareData && fixActionFor("eboot_elf") == FixAction::PrepareData);
    EXPECT(fixActionFor("network") == FixAction::SetupNetwork && fixActionFor("eboot_pin") == FixAction::ChooseFolder);
    EXPECT(fixActionFor("emulator") == FixAction::None && fixActionFor("future_check") == FixAction::None);
    EXPECT(!fixActionLabel(FixAction::SetupNetwork).empty() && fixActionLabel(FixAction::None).empty());
    for (const char* id : {"pwsh", "game", "eboot_pin", "param_sfo", "packages", "manifest", "eboot_elf", "emulator", "emulator_config", "servers", "network"}) {
        const std::string s = plainProblem(id);
        EXPECT(!s.empty() && s.back() == '.' && s.find('\n') == std::string::npos);  // one sentence
    }
    EXPECT(plainProblem("future_check").empty());

    // A split dump whose update folder is not named as the emulator overlays it: a rename button, a sentence that says so, and a guided run
    // that renames once and then stops instead of looping.
    {
        const std::string detail = "x/param.sfo (CUSA00568, update 01.33); split dump: base folder 'A' and update folder 'B' found; the emulator "
                                   "overlays an update only when it is named 'A-UPDATE' or 'A-patch'";
        const CheckResult rename{"param_sfo", false, detail, "Rename the update folder"};
        const CheckResult plain{"param_sfo", false, "missing x/param.sfo", ""};
        const CheckResult passed{"param_sfo", true, detail, ""};
        EXPECT(needsUpdateRename(rename) && !needsUpdateRename(plain) && !needsUpdateRename(passed));
        EXPECT(fixActionFor(rename) == FixAction::RenameUpdate && fixActionFor(plain) == FixAction::ChooseFolder);
        EXPECT(fixActionLabel(FixAction::RenameUpdate) == "Rename update folder");
        EXPECT(plainProblem(rename).find("new name") != std::string::npos && plainProblem(plain) == plainProblem("param_sfo"));
        const CheckResult hurt{"packages", false, "2 of 9 game package files are damaged: a, b", ""};
        const CheckResult none{"packages", false, "no .pkg files in x", ""};
        EXPECT(plainProblem(hurt).find("damaged: a, b.") != std::string::npos && plainProblem(none) == plainProblem("packages"));
        EXPECT(plainProblem({"packages", false, "a.pkg missing from the packages folder; x", ""}).find("files are missing") != std::string::npos);
        const std::vector<CheckResult> renameChecks = {{"game", true, "", ""}, rename};
        GuidedProgress gp;
        gp.checked = true;
        EXPECT(guidedNext(renameChecks, true, true, gp) == GuidedDo::RenameUpdate);
        gp.renameTried = true;
        EXPECT(guidedNext(renameChecks, true, true, gp) == GuidedDo::StepFailed);
    }

    // The guided run: what it does next, never repeating a job that did not fix its step.
    {
        const auto ok = [](const char* id) { return CheckResult{id, true, "", ""}; };
        const auto bad = [](const char* id) { return CheckResult{id, false, "", ""}; };
        const std::vector<CheckResult> none;
        GuidedProgress gp;
        EXPECT(guidedNext(none, false, true, gp) == GuidedDo::NeedsPowerShell);
        EXPECT(guidedNext(none, true, false, gp) == GuidedDo::Find);
        gp.findTried = true;
        EXPECT(guidedNext(none, true, false, gp) == GuidedDo::NeedsGame);
        EXPECT(guidedNext(none, true, true, gp) == GuidedDo::Check);
        gp.checked = true;
        const std::vector<CheckResult> needData = {ok("pwsh"), ok("game"), bad("manifest"), bad("eboot_elf"), bad("network")};
        EXPECT(guidedNext(needData, true, true, gp) == GuidedDo::Prepare);
        gp.prepareTried = true;
        EXPECT(guidedNext(needData, true, true, gp) == GuidedDo::NeedsData);
        const std::vector<CheckResult> needNet = {ok("pwsh"), ok("game"), ok("manifest"), ok("eboot_elf"), bad("network")};
        EXPECT(guidedNext(needNet, true, true, gp) == GuidedDo::Network);
        gp.networkTried = true;
        EXPECT(guidedNext(needNet, true, true, gp) == GuidedDo::NeedsNetwork);
        const std::vector<CheckResult> done = {ok("pwsh"), ok("game"), ok("manifest"), ok("eboot_elf"), ok("network"), bad("emulator_config")};
        EXPECT(guidedNext(done, true, true, gp) == GuidedDo::Done);  // a session start writes emulator_config
        EXPECT(guidedNext({bad("emulator")}, true, true, gp) == GuidedDo::NeedsRelease);
        // A step that failed without results stops the run; it never loops and never asks for UAC again.
        {
            GuidedProgress f;
            f.checked = true;
            EXPECT(guidedNext(none, true, true, f) == GuidedDo::StepFailed);  // checked, nothing came back (timeout or no results)
            GuidedProgress prep;
            prep.checked = true;
            prep.prepareTried = true;
            prep.failed = true;
            EXPECT(guidedNext(needData, true, true, prep) == GuidedDo::StepFailed);  // Prepare failed
            EXPECT(guidedNext(none, true, true, prep) == GuidedDo::StepFailed);
            GuidedProgress n;
            n.checked = true;
            n.networkTried = true;
            n.failed = true;
            EXPECT(guidedNext(needNet, true, true, n) == GuidedDo::StepFailed);  // UAC declined or the network step errored
            EXPECT(guidedNext(none, true, true, n) == GuidedDo::StepFailed);
            n.failed = false;
            EXPECT(guidedNext(none, true, true, n) == GuidedDo::StepFailed);  // empty results even without a note
        }
        EXPECT(guidedStepDone(needNet, GuidedStep::FindGame) && guidedStepDone(needNet, GuidedStep::PrepareData));
        EXPECT(!guidedStepDone(needNet, GuidedStep::Network) && !guidedStepDone(needNet, GuidedStep::Verify));
        EXPECT(!guidedStepDone(needData, GuidedStep::PrepareData) && guidedStepDone(done, GuidedStep::Verify));
        EXPECT(!guidedStepDone(none, GuidedStep::FindGame));
        EXPECT(!guidedStepDone({ok("pwsh")}, GuidedStep::FindGame) && !guidedStepDone({ok("pwsh")}, GuidedStep::Network));  // not in the results: not done
    }

    // Free disk space: a warning below 1 GiB, none at or above.
    EXPECT(lowDiskWarning(kLowDiskBytes, "D:").empty() && lowDiskWarning(5ull << 30, "D:").empty());
    {
        const std::string w1 = lowDiskWarning(kLowDiskBytes - 1, "D:");
        EXPECT(w1.find("D:") != std::string::npos && w1.find("1023 MB") != std::string::npos);
        EXPECT(lowDiskWarning(0, "").find("data folder") != std::string::npos);
    }


    // Network setup note: plain words per exit code, from the setup's own log.
    {
        const std::string stamp = "2026-12-07T09:05:03 ";
        const std::string log = stamp + "Adding the address\n" + stamp + "The network setup failed in this step: write the hosts redirects\n" +
                                stamp + "Reason: Access to the path is denied.\n";
        const NetworkFailure f = parseNetworkSetupLog(log);
        EXPECT(f.step == "write the hosts redirects" && f.reason == "Access to the path is denied.");
        // The last failure wins; a reason belongs to the step before it.
        const std::string two = log + stamp + "The network setup failed in this step: add the firewall rule\n";
        EXPECT(parseNetworkSetupLog(two).step == "add the firewall rule" && parseNetworkSetupLog(two).reason.empty());
        // UTF-8 BOM, CRLF lines, lines without a time stamp.
        const std::string bom = "\xEF\xBB\xBF" "The network setup failed in this step: make the address\r\nReason: no adapter\r\n";
        EXPECT(parseNetworkSetupLog(bom).step == "make the address" && parseNetworkSetupLog(bom).reason == "no adapter");
        EXPECT(parseNetworkSetupLog("").step.empty() && parseNetworkSetupLog("nothing useful\n").step.empty());

        const std::string n3 = networkSetupNote(3, log, true);
        EXPECT(n3.find("The network setup stopped at: write the hosts redirects.") != std::string::npos);
        EXPECT(n3.find("Reason: Access to the path is denied.") != std::string::npos);
        EXPECT(n3.find("antivirus") != std::string::npos);
        EXPECT(n3.find("\"Save bug report\"") != std::string::npos && n3.size() > 12 && n3.substr(n3.size() - 14) == " [exit code 3]");
        EXPECT(networkSetupNote(3, two, true).find("antivirus") == std::string::npos);
        EXPECT(networkSetupNote(3, bom, true).find("stopped at: make the address.") != std::string::npos);
        // No log, or a log from an earlier setup: no step is claimed.
        for (const std::string& n : {networkSetupNote(3, "", true), networkSetupNote(3, log, false)}) {
            EXPECT(n.find("A step of the network setup did not work.") == 0 && n.find("stopped at") == std::string::npos);
            EXPECT(n.find("[exit code 3]") != std::string::npos && n.find("Save bug report") != std::string::npos);
        }
        EXPECT(networkSetupNote(1, "", false).find("administrator") != std::string::npos && networkSetupNote(1, "", false).find("[exit code 1]") != std::string::npos);
        EXPECT(networkSetupNote(2, "", false).find("restart") != std::string::npos && networkSetupNote(2, "", false).find("[exit code 2]") != std::string::npos);
        EXPECT(networkSetupNote(4, "", false).find("firewall rules") != std::string::npos && networkSetupNote(4, "", false).find("[exit code 4]") != std::string::npos);
        EXPECT(networkSetupNote(9, log, true) == "The network setup ended with exit code 9.");
    }

    // Where the network setup's logs may be: every place D1Paths.ps1 could resolve Staging to, then the temp folder. Made-up folders.
    {
        using V = std::vector<std::string>;
        const auto has = [](const V& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); };
        // What a real install's paths.json holds (root, game, server_bin, shadps4; no workspace, no staging), moved or not.
        StagingInputs real;
        real.cfgRoot = "X:\\sample-data";
        real.pathsJsonFolder = "X:\\sample-config\\ProjectTiger";
        real.defaultRoot = "X:\\sample-default";
        real.tempFolder = "X:\\sample-temp";
        const V r = networkSetupLogFolders(real);
        EXPECT(has(r, "X:\\sample-data\\d1preservation-main\\cfw-staging"));  // what the script uses with a root set
        EXPECT(has(r, "X:\\sample-config\\ProjectTiger\\staging"));          // tester mode without a root
        EXPECT(has(r, "X:\\sample-default\\d1preservation-main\\cfw-staging") && r.back() == "X:\\sample-temp");
        // An explicit staging key and D1_STAGING.
        StagingInputs s = real;
        s.cfgStaging = "X:\\cfg-staging";
        s.envStaging = "X:\\env-staging";
        const V sv = networkSetupLogFolders(s);
        EXPECT(sv[0] == "X:\\env-staging" && has(sv, "X:\\cfg-staging"));
        // A workspace only (file and environment), a root with a trailing separator.
        StagingInputs w;
        w.cfgWorkspace = "X:\\cfg-work";
        w.envWorkspace = "X:\\env-work\\\\";
        w.envRoot = "X:\\env-root\\\\";
        w.tempFolder = "X:\\sample-temp";
        const V wv = networkSetupLogFolders(w);
        EXPECT(has(wv, "X:\\cfg-work\\cfw-staging") && has(wv, "X:\\env-work\\cfw-staging") && has(wv, "X:\\env-root\\d1preservation-main\\cfw-staging"));
        // Neither: only the default root's folder and TEMP. D1_PATHS_CONFIG decides pathsJsonFolder (the caller passes that file's folder).
        StagingInputs n;
        n.defaultRoot = "X:\\sample-default";
        n.tempFolder = "X:\\sample-temp";
        EXPECT((networkSetupLogFolders(n) == V{"X:\\sample-default\\d1preservation-main\\cfw-staging", "X:\\sample-temp"}));
        StagingInputs moved = n;
        moved.pathsJsonFolder = "X:\\moved-config";
        EXPECT(has(networkSetupLogFolders(moved), "X:\\moved-config\\staging"));
        // No duplicates, and nothing empty.
        StagingInputs d;
        d.envStaging = "X:\\sample-temp";
        d.tempFolder = "X:\\sample-temp\\\\";
        EXPECT(networkSetupLogFolders(d).size() == 1);
        EXPECT(networkSetupLogFolders(StagingInputs{}).empty());
    }
    // Exit codes 1, 2 and 4: both causes of 2, the retry and the report advice.
    {
        const std::string byHand = "2026-12-07T09:05:03 Could not add the adapter automatically: access denied\n";
        EXPECT(networkSetupNote(2, byHand, true).find("by hand") != std::string::npos && networkSetupNote(2, byHand, true).find("[exit code 2]") != std::string::npos);
        const std::string plain = networkSetupNote(2, byHand, false);  // an old log says nothing about this run
        EXPECT(plain.find("Restart the PC") != std::string::npos && plain.find("numbered steps") != std::string::npos);
        EXPECT(networkSetupNote(2, "", true).find("numbered steps") != std::string::npos);
        EXPECT(networkSetupNote(1, "", false).find("could not start") != std::string::npos);
        EXPECT(networkSetupNote(4, "", false).find("Save bug report") != std::string::npos);
    }
    // sku_config.txt: the game checks only the two header words (01 00 00 00 00 00 00 00) and the signature. A missing file or a wrong header REFUSES the
    // start; a size the format can't have, or a file that could not be read, is a WARNING that never blocks. No hash anywhere.
    {
        const std::string head = std::string("\x01\0\0\0\0\0\0\0", 8);
        EXPECT(skuConfigHeaderGood(head) && skuConfigHeaderGood(head + "tail") && !skuConfigHeaderGood(head.substr(0, 7)) && !skuConfigHeaderGood(""));
        EXPECT(!skuConfigHeaderGood(std::string("\x02\0\0\0\0\0\0\0", 8)) && !skuConfigHeaderGood(std::string("\x01\0\0\0\x01\0\0\0", 8)));
        EXPECT(skuConfigGood(true, 440, head) && skuConfigGood(true, 424, head) && !skuConfigGood(true, 441, head) && !skuConfigGood(true, 439, head) && !skuConfigGood(false, 440, head));
        EXPECT(std::string(kSkuConfigDamagedText) ==
               "sku_config.txt in your game folder is damaged or missing (the game checks its signature and closes itself about 6 seconds in). "
               "Copy it again from your own dump in binary mode.");
        EXPECT(std::string(kSkuConfigSizeText) ==
               "sku_config.txt has a size the game's format can't have. If the game closes itself about 6 seconds in, copy it again from your own "
               "dump in binary mode.");

        // good: ok, nothing to read about it
        const CheckResult ok = skuConfigCheck(true, true, 440, head);
        EXPECT(ok.ok && ok.id == kSkuFileCheckId);
        EXPECT(skuConfigCheck(true, true, 424, head).ok);  // a European copy: one block shorter
        // missing: refuses
        const CheckResult missing = skuConfigCheck(false, true, 0, "");
        EXPECT(!missing.ok && missing.id == "sku_file" && missing.detail == kSkuConfigDamagedText && !isWarningCheckId(missing.id));
        // wrong header (first word, second word, too short to hold one): refuses, whatever the size
        for (const std::string& bad : {std::string("\x02\0\0\0\0\0\0\0", 8), std::string("\x01\0\0\0\x01\0\0\0", 8), std::string("\x01\0\0", 3)}) {
            const CheckResult c = skuConfigCheck(true, true, 440, bad);
            EXPECT(!c.ok && c.id == "sku_file" && c.detail == kSkuConfigDamagedText);
            EXPECT(skuConfigCheck(true, true, 441, bad).id == "sku_file");
        }
        // another size with a good header: a warning
        for (const unsigned long long size : {439ull, 441ull, 8ull, 4096ull}) {
            const CheckResult c = skuConfigCheck(true, true, size, head);
            EXPECT(!c.ok && c.id == kSkuSizeCheckId && c.detail == kSkuConfigSizeText && isWarningCheckId(c.id));
        }
        // there but unreadable: a warning, not a refusal (and no claim about the header)
        const CheckResult unread = skuConfigCheck(true, false, 440, "");
        EXPECT(!unread.ok && unread.id == kSkuSizeCheckId && unread.detail == kSkuConfigUnreadableText && isWarningCheckId(unread.id));

        // the refusal stops a start and names the text; the warnings do not stop it and keep Setup on screen (hasWarning)
        const std::vector<CheckResult> refused = {{"game", true, "d", ""}, {"packages", true, "d", ""}, missing};
        EXPECT(blockingChecksText(refused).find(kSkuConfigDamagedText) != std::string::npos);
        EXPECT(nextStepFor(refused, true) == NextStep::FindGame && !hasWarning(refused) && !allChecksPassed(refused, 0));
        const CheckResult sizeWarn = skuConfigCheck(true, true, 441, head);
        const std::vector<CheckResult> warned = {{"game", true, "d", ""}, sizeWarn};
        EXPECT(blockingChecksText(warned).empty() && nextStepFor(warned, true) == NextStep::Play && hasWarning(warned) && allChecksPassed(warned, 0));
        const std::vector<CheckResult> unreadable = {{"game", true, "d", ""}, unread};
        EXPECT(blockingChecksText(unreadable).empty() && nextStepFor(unreadable, true) == NextStep::Play && hasWarning(unreadable));
        EXPECT(plainCheckLabel(kSkuFileCheckId) != kSkuFileCheckId && plainCheckLabel(kSkuSizeCheckId) != kSkuSizeCheckId);
        EXPECT(fixActionFor(kSkuFileCheckId) == FixAction::ChooseFolder);
        EXPECT(blockingChecksText({{"game", true, "d", ""}, ok}).empty() && nextStepFor({{"game", true, "d", ""}, ok}, true) == NextStep::Play && !hasWarning({ok}));
        EXPECT(isWarningCheckId("sku_config") && !isWarningCheckId("game") && !isWarningCheckId(kSkuFileCheckId));
    }
    {
        // The old network setup's redirects, when still in the hosts file, are a warning with its own button (never a stop).
        EXPECT(nextStepFor({{"game", true, "d", ""}, {"network", false, "failing: x", "y"}}, true) == NextStep::SetupNetwork);
        const std::vector<CheckResult> old = {{"game", true, "d", ""}, {"old_network", false, "n", "f"}};
        EXPECT(isWarningCheckId("old_network") && hasWarning(old) && blockingChecksText(old).empty());
        EXPECT(nextStepFor(old, true) == NextStep::Play && allChecksPassed(old, 0));
        EXPECT(fixActionFor("old_network") == FixAction::RemoveOldNetwork && fixActionLabel(FixAction::RemoveOldNetwork) == "Remove it");
        // modules: a failed row sends the tester back to the dump; a missing sce_module folder or library fails it too
        EXPECT(fixActionFor("modules") == FixAction::ChooseFolder && plainProblem("modules").find("sce_module") != std::string::npos);
        EXPECT(nextStepFor({{"game", true, "d", ""}, {"modules", false, "x", "y"}}, true) == NextStep::FindGame);
        for (const char* id : {"modules_other", "modules_unread", "packages_missing"}) {
            const std::vector<CheckResult> mm = {{"game", true, "d", ""}, {id, false, "n", "f"}};
            EXPECT(isWarningCheckId(id) && hasWarning(mm) && blockingChecksText(mm).empty() && nextStepFor(mm, true) == NextStep::Play && allChecksPassed(mm, 0));
        }
        EXPECT(plainCheckLabel("old_network") == "Old network setup" && plainProblem("old_network").find("no longer needs it") != std::string::npos);
    }
    fs::remove_all(tmp);
    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::puts("setup_tests: all passed");
    return 0;
}
