#!/bin/sh
# SPDX-License-Identifier: BSD-3-Clause
# The vchiq library's test suite (README.md).
#
#   run.sh [pytest options]             the hardware suite, e.g. run.sh -m smoke --server amiga-pi4
#   run.sh host [pytest options]        the logic tier (the device's sources under vamos), the code
#                                       gates and traceability; no Amiga. Needs dtc.
#
# Give an option that names a directory as --build-dir=PATH, with the equals sign: pytest takes a
# separate existing path for a place to collect from, and then finds neither conftest.py nor pytest.ini.
# The hardware tests run only after the machine's owner agreed to the round.
# The suite builds on emu68-common's test harness, which the stack installs to
# <stack>/install/share/emu68-testing ($EMU68_TESTING names another place): build the stack first.
# The first run creates tests/.venv from the harness's requirements.txt and this suite's.
set -e
here=$(cd "$(dirname "$0")" && pwd)
harness=${EMU68_TESTING:-$here/../../../install/share/emu68-testing}
if [ ! -f "$harness/emu68test/plugin.py" ]; then
    echo "run.sh: no test harness in $harness: build the stack (scripts/docker-build.sh --target emu68-common)" >&2
    exit 10
fi
if [ -f "$here/../../emu68-common/testing/check-installed.sh" ]; then      # not in a checkout of its own
    sh "$here/../../emu68-common/testing/check-installed.sh" "$harness" || exit 10
fi
venv="$here/.venv"
if [ ! -x "$venv/bin/python" ]; then
    python3 -m venv "$venv"
    "$venv/bin/pip" install -q -r "$harness/requirements.txt" -r "$here/requirements.txt"
fi
export PYTHONPATH="$harness${PYTHONPATH:+:$PYTHONPATH}"
cd "$here"
case "${1:-}" in
    host)
        shift
        exec "$venv/bin/python" -m pytest logic gates "$@"
        ;;
    *)
        exec "$venv/bin/python" -m pytest --ignore=gates --ignore=logic "$@"
        ;;
esac
