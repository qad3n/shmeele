#!/bin/sh
set -e
cd "$(dirname "$0")"
.venv/bin/python tools/mod.py build install run
