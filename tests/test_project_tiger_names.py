# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright 2026 Project Tiger contributors
"""The old project name stays only where it has to: every text file of the repository is searched, and each remaining use is listed here (offline)."""
import re
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OLD = re.compile(r'd1[ _-]?reimagined', re.I)
# Addresses that are live under the old name: the site, the repositories' former names and the video channel.
# (the website's tests write some of them as regular expressions, with `\.` and `\/`)
ADDRESSES = re.compile(r'd1reimagined\\?\.(?:com|bsky\.social)|d1reimagined-(?:source|data|shadps4)|github\.com/p3n1cillin/d1reimagined|youtube\\?\.com\\?/@d1reimagined', re.I)
# Records of the past, and the lab's own research tools and patches. These tests of the old names are exempt too.
SKIPPED = ('lab/', 'notes/', 'ps4/patches/', 'tests/test_project_tiger_', 'tests/test_server_firewall.py', 'tests/test_this_pc_guardian.py',
           'tools/launcher/tests/folders_tests.cpp')
CONF = ['/d1reimagined")', '/D1Reimagined")', '"$HOME/.d1reimagined")']              # d1_folder's old name in the Unix scripts
PYTHON = ['"D1Reimagined")', '"d1reimagined")', 'QSettings("d1reimagined"']       # user_folder's old name, and the old settings store
RUST = ['"d1reimagined"', '".d1reimagined"']
# file: the exact pieces of text that may name it, all to find or move what an earlier release left.
ALLOWED = {
    'linux/d1-folders.sh': ['/d1reimagined"', '/D1Reimagined"', '/.d1reimagined"'],
    'linux/d1-linux.sh': CONF,
    'macos/d1-mac.sh': CONF + ['com.apple/d1reimagined'],
    'macos/Play-macOS.command': CONF,
    'linux/d1-launcher.py': PYTHON + ['"d1-reimagined.desktop"'],
    'native/launcher/d1-native-launcher.py': PYTHON + ['"d1-reimagined-native.desktop"'],
    'tools/item_manager/item_manager.py': PYTHON + ['".d1reimagined"'],
    'tools/ps4_setup/d1paths.py': ["old='d1reimagined'"],
    'tools/ps4_setup/D1Paths.ps1': ['else d1reimagined', "'d1reimagined'"],
    'tools/ps4_setup/d1-lab-net.ps1': ["'D1 Reimagined servers'"],
    'tools/ps4_setup/d1_cui_settings.py': ["fnv('d1reimagined.video.'", "fnv('d1reimagined_video')"],   # ids in the game's data
    'tools/launcher/src/folders.cpp': [r'L"\\d1reimagined"'],
    'tools/launcher/include/d1l/folders.h': [r'\d1reimagined'],
    'tools/launcher/src/destiny_main.cpp': ['D1ReimaginedDestinyLauncher', 'moved d1reimagined to', 'd1reimagined could not', 'both d1reimagined and', 'a link at d1reimagined to', 'so d1reimagined stays'],
    'ps4/d1-server/crates/d1-mp/src/store_dir.rs': RUST,
    'ps4/d1-server/crates/d1-responder/src/player_store.rs': RUST,
    'ps4/d1-server/crates/d1-responder/src/main.rs': RUST,
    'ps4/d1-server/crates/d1-item-manager/src/paths.rs': ['"d1reimagined"'],
    'ps4/d1-server/crates/d1-item-manager/src/state.rs': ['".d1reimagined"'],
    'README.md': ['former `d1reimagined`'],
    'data/README.md': ['[d1reimagined]', '`d1reimagined`'],
    'docs/REPOSITORY-CONSOLIDATION.md': ['d1reimagined/master', 'd1reimagined/preserve', 'd1reimagined-master'],
    'tests/test_explorer.py': ["'d1reimagined'"],                              # the folder an earlier release left
    'tests/test_forge.py': ["'d1reimagined'"],                              # the folder an earlier release left
    'tests/test_macos_tools.py': CONF,
    'website/tests/old-repositories.test.mjs': ['(project-tiger|d1reimagined)-(shadps4|website)'],
    'tests/test_release_workflows.py': ['(project-tiger|d1reimagined)-shadps4'],
    'tests/test_hosting_scripts.py': [r'd1reimagined\.com'],
    # The website: the Cloudflare Worker, database and preview host names that are live, the old file name of the mark,
    # the reserved player name, and the zips releases up to 0.1.14 were published as.
    'website/wrangler.jsonc': ['"d1reimagined"', '"d1reimagined-content"'],
    'website/wrangler.redirect.jsonc': ['"d1reimagined-www"'],
    'website/ASSET_LICENSES.md': ['d1reimagined-mark-1024.png'],
    'website/worker/discord-updates.mjs': ['D1Reimagined-tester-', "'D1Reimagined'"],
    'website/worker/index.mjs': ['-d1reimagined.*.workers.dev'],
    # a name no player can take
    'website/worker/player-accounts.mjs': ['|d1reimagined/'],
    'website/worker/releases.mjs': ['D1Reimagined-*'],
    'website/worker/tester-account.mjs': ["'d1reimagined'"],
    'website/tests/player-accounts.test.mjs': ["'d1reimagined'"],
    'website/tests/bug-triage.test.mjs': ['D1Reimagined-report.zip'],
    'website/tests/releases.test.mjs': ['D1Reimagined-tester-'],
    'website/tests/reports.test.mjs': ['live-data-d1reimagined.'],
    'website/tests/security.test.mjs': ['foundation-d1reimagined.'],
    'website/tests/tester-account.test.mjs': ['preview.d1reimagined.workers.dev'],
    'website/tests/tester-guides.test.mjs': ['D1Reimagined-tester-', 'D1Reimagined-linux-', 'then D1Reimagined up'],
    'website/tests/tester-relay.test.mjs': ["'D1Reimagined/", 'tester-relay-d1reimagined.'],
}


class Names(unittest.TestCase):
    def test_the_old_name_is_only_where_it_is_listed(self):
        lines = subprocess.run(['git', '-C', str(ROOT), 'grep', '--untracked', '-I', '-n', '-z', '-i', '-E', OLD.pattern],
                               capture_output=True, check=True).stdout.decode('utf-8', 'replace').splitlines()
        found = []
        for entry in lines:
            name, number, line = entry.split('\0', 2)
            if name.startswith(SKIPPED) or 'Copyright' in line:
                continue
            rest = ADDRESSES.sub('', line)
            for piece in ALLOWED.get(name, ()):
                rest = rest.replace(piece, '')
            if OLD.search(rest):
                found.append(f'{name}:{number}: {line.strip()[:120]}')
        self.assertEqual(found, [], 'name it Project Tiger (projecttiger, ProjectTiger), or list why the old name has to stay')


if __name__ == '__main__':
    unittest.main()
