#!/bin/sh
# finds python and runs the installer, see setup/setup.py --help
command -v python3 >/dev/null || {
    echo "meelemod: install Python 3.9 or newer first" >&2
    exit 1
}
exec python3 "$(dirname "$0")/setup/setup.py" "$@"
