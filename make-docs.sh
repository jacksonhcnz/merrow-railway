#!/bin/sh
# Copies the finished browser version and the 3DS file into docs/, which GitHub Pages serves. Run ./build.sh and ./build-web.sh first.
set -e; cd "$(dirname "$0")"
if grep -aq 'dev\.txt' merrow-railway.3dsx build/web/game.js; then echo "These are developer builds: build again without DEV." >&2; exit 1; fi
mkdir -p docs/surface; cp build/web/*.* docs/; cp build/web/surface/* docs/surface/; cp merrow-railway.3dsx docs/; touch docs/.nojekyll
python3 - <<'PY'
import re
v = re.search(r'GAME_VERSION "([^"]+)"', open("source/core.h").read()).group(1); p = "docs/index.html"; s = open(p).read()
def put(a, b):
    global s
    assert s.count(a) == 1, a
    s = s.replace(a, b)
put('</section>', f''' <h2 class="dl">Play it on a 3DS</h2>
 <p><a href="merrow-railway.3dsx" download>Download version {v} for 3DS</a> (3 MB). It needs a 3DS with the Homebrew Launcher, or the Azahar emulator. Copy it to the <b>3ds</b> folder on the SD card.</p>
</section>''')
put('</style>', '.help .dl{margin-top:30px}.help a{color:#ffe07a}\n</style>')
for f in ("runtime.js", "game.js"): put(f'src="{f}"', f'src="{f}?v={v}"')  # so a new version is not mixed with an old one
open(p, "w").write(s)
PY
echo "docs is ready"
