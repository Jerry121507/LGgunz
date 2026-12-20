#!/bin/bash
set -eu
cd "$(dirname "$0")"
if [ ! -f dist/index.html ]; then python3 build.py; fi
exec python3 serve.py --open
