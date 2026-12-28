# SPDX-License-Identifier: GPL-2.0-or-later
"""What the game's log says of where you are: its last state, its world, and how many worlds it has loaded. It reads on from where it was: the
native game writes so much that the last few hundred KB often name no state at all."""
FIRST = 12_000_000            # bytes from the end, to begin with


class GameLog:
    def __init__(self, path):
        self.path, self.at, self.rest = path, None, b''
        self.state, self.world, self.loads = None, None, 0

    def read(self):
        """(state, world, worlds loaded so far); what was known before when there is nothing to read."""
        try:
            with open(self.path, 'rb') as f:
                size = f.seek(0, 2)
                if self.at is None or size < self.at:         # (a new game writes a new one)
                    self.at, self.rest = max(0, size - FIRST), b''
                f.seek(self.at)
                new = f.read(size - self.at)
                self.at = size
        except (OSError, TypeError):
            return self.state, self.world, self.loads
        lines = (self.rest + new.replace(b'\0', b'')).split(b'\n')
        self.rest = lines.pop()[-4000:]
        for line in lines:
            if b"Entering state '" in line:
                self.state = line.split(b"Entering state '", 1)[1].split(b"'", 1)[0].decode(errors='replace')
            elif b'successfully changed world to: ' in line:
                self.world = line.split(b'successfully changed world to: ', 1)[1].strip().decode(errors='replace')
                self.loads += 1
        return self.state, self.world, self.loads
