import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))

from rs_keylights import keys  # noqa: E402

# Made-up keys for the files the tests make (builders.py): none of the game's is needed, or in this repository.
TEST_KEYS = {"archive": bytes(range(32)), "archive-iv": bytes(range(100, 116)), "profile": bytes(range(40, 72)),
             "chart-mac": bytes(range(140, 172)), "chart-pc": bytes(range(200, 232))}
keys.use(TEST_KEYS)
