#!/bin/bash
# Capture portmaster/screenshot.png (640x480) from the host build under Xvfb. Needs: xvfb, python3 + Pillow.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
xvfb-run -a -s "-screen 0 1280x720x24" "$ROOT/build/factoryfrontier" --shot /tmp/ff_shot.bmp --warm 40 --spawn 109 50 --zoom 1 >/dev/null 2>&1
python3 -I -c "
from PIL import Image
im=Image.open('/tmp/ff_shot.bmp').convert('RGB').resize((640,360),Image.LANCZOS)
cv=Image.new('RGB',(640,480),(12,16,22)); cv.paste(im,(0,60)); cv.save('$ROOT/portmaster/screenshot.png')"
