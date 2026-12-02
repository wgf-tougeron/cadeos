#!/usr/bin/env bash
# Runs Cadeos and records what is needed to understand a slowness or a freeze:
#   - Cadeos's own log (every call of 50 ms or more, with what it called);
#   - every 20 seconds, where Cadeos is spending its time (the stacks of all its
#     threads, through gdb), so that even a freeze of hours shows where it is stuck;
#   - the machine: processors, memory, graphics, local or remote display.
# Everything ends up in one archive to attach to a GitHub issue.
#
# Usage:  ./diagnose.sh [study.cdos]
#   Do what is slow (open the study...), then close Cadeos. If it is frozen,
#   press Ctrl+C in this terminal: Cadeos is stopped and the archive is made.
# The archive holds your objects' names and your files' paths: read it before
# making it public if they are confidential.
set -u
here="$(cd "$(dirname "$0")" && pwd)"
study="${1:-}"
if [ -n "$study" ]; then
    study="$(cd "$(dirname "$study")" && pwd)/$(basename "$study")"
    [ -f "$study" ] || { echo "No such file: $1"; exit 1; }
fi
interval="${CADEOS_DIAGNOSE_INTERVAL:-20}"   # seconds between two stack samples

# The Release build (as run.sh), unless CADEOS_BIN names another executable.
bin="${CADEOS_BIN:-}"
if [ -z "$bin" ]; then
    "$here/build.sh" || { echo "The build failed: see above."; exit 1; }
    bin="$here/build/cadeos"
fi

out="$HOME/cadeos-diagnostic-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$out"
echo "Recording into $out"

# --- The machine -----------------------------------------------------------
{
    echo "date: $(date -Iseconds)"
    echo "cadeos: $("$bin" --version 2>/dev/null)"
    echo "system: $(uname -srm)"
    [ -r /etc/os-release ] && grep -E '^PRETTY_NAME=' /etc/os-release
    echo "processors: $(nproc)"
    free -h 2>/dev/null | sed 's/^/memory: /'
    echo "DISPLAY=${DISPLAY:-} WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-} XDG_SESSION_TYPE=${XDG_SESSION_TYPE:-}"
    echo "remote session (ssh): ${SSH_CONNECTION:+yes}${SSH_CONNECTION:-no}"
    for p in x2goagent Xvnc vncserver xrdp nxagent; do pgrep -x "$p" >/dev/null 2>&1 && echo "running: $p"; done
    if command -v glxinfo >/dev/null 2>&1; then
        glxinfo -B 2>/dev/null | grep -Ei 'renderer|vendor|version|direct rendering'
    else
        echo "glxinfo: not installed"
    fi
    command -v lspci >/dev/null 2>&1 && lspci 2>/dev/null | grep -Ei 'vga|3d|display'
    if [ -n "$study" ]; then
        echo "study: $(du -h "$study" | cut -f1) ($study)"
    fi
    echo "file system of the study: $( [ -n "$study" ] && df -hT "$study" 2>/dev/null | tail -1)"
} > "$out/machine.txt" 2>&1

# --- Cadeos, under gdb when it is there --------------------------------------
log="$out/cadeos-log.txt"
stacks="$out/stacks.txt"
if command -v gdb >/dev/null 2>&1; then
    cat > "$out/.sampler.py" <<'EOF'
import gdb, os, time
gdb.execute("set pagination off")
gdb.execute("set confirm off")
gdb.execute("set print thread-events off")
gdb.execute("set print inferior-events off")
gdb.execute("handle SIGUSR2 stop print nopass")   # the samples (never given to Cadeos)
gdb.execute("handle SIGPIPE nostop noprint pass")
def quote(s):
    return "'" + s.replace("'", "'\\''") + "'"
args = os.environ.get("CADEOS_STUDY", "")
gdb.execute("run " + (quote(args) + " " if args else "") + "2>" + quote(os.environ["CADEOS_LOG"]))
start = time.time()
while gdb.selected_inferior().pid:
    print("\n===== sample at %s (%.0f s after the start) =====" % (time.strftime("%H:%M:%S"), time.time() - start))
    try:
        gdb.execute("thread apply all bt 60")
    except gdb.error as e:
        print("(no stack: %s)" % e)
    gdb.execute("continue")
EOF
    CADEOS_STUDY="$study" CADEOS_LOG="$log" setsid gdb -q -batch -x "$out/.sampler.py" --args "$bin" \
        </dev/null >"$stacks" 2>&1 &
    runner=$!
    # Cadeos is gdb's child.
    pid=""
    for _ in $(seq 1 100); do
        pid="$(pgrep -P "$runner" -x cadeos | head -1)"
        [ -n "$pid" ] && break
        sleep 0.2
    done
    echo "Cadeos is running (stacks every $interval s). Close it when done; frozen: Ctrl+C here."
else
    echo "gdb is not installed: only Cadeos's log is recorded (a freeze will not show where it is stuck)."
    echo "(To install it: sudo apt install gdb)"
    if [ -n "$study" ]; then "$bin" "$study" 2>"$log" & else "$bin" 2>"$log" & fi
    runner=$!
    pid=$runner
fi

stopped=0
trap 'stopped=1' INT
while kill -0 "$runner" 2>/dev/null; do
    if [ "$stopped" = 1 ]; then
        echo; echo "Stopping Cadeos..."
        [ -n "$pid" ] && kill -USR2 "$pid" 2>/dev/null   # one last sample
        sleep 3
        [ -n "$pid" ] && kill -KILL "$pid" 2>/dev/null
        stopped=2
    fi
    for _ in $(seq 1 "$interval"); do
        kill -0 "$runner" 2>/dev/null || break
        [ "$stopped" = 1 ] && break
        sleep 1
    done
    [ "$stopped" = 0 ] && [ -n "$pid" ] && command -v gdb >/dev/null 2>&1 && kill -USR2 "$pid" 2>/dev/null
done
trap - INT
wait "$runner" 2>/dev/null
rm -f "$out/.sampler.py"

archive="$out.tar.gz"
tar -czf "$archive" -C "$(dirname "$out")" "$(basename "$out")"
echo
echo "Done: $archive"
echo "Attach it to the GitHub issue (drag and drop it into a comment)."
