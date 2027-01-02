# SPDX-License-Identifier: GPL-2.0-or-later
# Settings and locations for every ps4/hosting script. The defaults are NEUTRAL: they put things at the hosted
# server's usual folders (/srv/d1, /srv/d1-relay) but pin none of its accounts, supervisor or dev-key rules, which is
# right for a local machine. The hosted server must set the values in hosting.env.hosted.example to behave as it does
# today. See README.md ("Settings").
#
# Settings file: /etc/d1-hosting.env, or $D1H_ENV_FILE when that is set AND the file is trusted: owned by root or by
# the invoking real user, and not writable by its group or by others. (Under `sudo up` the file `up` wrote is root's;
# the relay's sudo path never carries D1H_ENV_FILE, see systemd/sudoers.d1-relay.in, so it reads /etc only.) Plain
# NAME=value lines; the file wins over the environment.
# D1H_HERE: this folder, with the script's own symlinks followed by hand (readlink -f is missing on older macOS).
d1h_src=${BASH_SOURCE[0]}
while [[ -L $d1h_src ]]; do
  d1h_d=$(cd "$(dirname "$d1h_src")" && pwd -P); d1h_src=$(readlink "$d1h_src"); [[ $d1h_src == /* ]] || d1h_src=$d1h_d/$d1h_src
done
D1H_HERE=$(cd "$(dirname "$d1h_src")" && pwd -P)
unset d1h_src d1h_d
# d1h_owner_mode_ok OWNER MODE REALUID: the trust decision on its own, so it can be tested with made-up values.
# True when OWNER is root or REALUID and MODE (octal, as stat -c %a prints it) has no group or world write bit.
d1h_owner_mode_ok() {
  local owner=$1 mode=$2 ruid=$3
  [[ $owner =~ ^[0-9]+$ && $mode =~ ^[0-7]{3,4}$ && $ruid =~ ^[0-9]+$ ]] || return 1
  [[ $owner == 0 || $owner == "$ruid" ]] || return 1
  (( (8#$mode & 8#022) == 0 ))
}
# d1h_trusted_file FILE: a regular file (not a symlink), readable, passing d1h_owner_mode_ok for the real user.
d1h_trusted_file() {
  local f=$1 owner mode
  [[ ! -L $f && -f $f && -r $f ]] || return 1
  owner=$(stat -c %u "$f" 2>/dev/null) || return 1
  mode=$(stat -c %a "$f" 2>/dev/null) || return 1
  d1h_owner_mode_ok "$owner" "$mode" "$(id -ru)"
}
# d1h_supervisor_pick SETTING EUID SRV_USER UNIT_PRESENT(1/0): which supervisor, as a decision on its own (testable).
# auto never falls back to process mode for root with a service user configured: that is a host where the d1set@
# unit is expected, and silently running sets unconfined would be wrong (returns 2 with the reason).
d1h_supervisor_pick() {
  local setting=$1 euid=$2 user=$3 unit=$4
  case $setting in
    systemd|process) echo "$setting"; return 0;;
    auto) ;;
    *) echo "d1h: D1H_SUPERVISOR must be auto, systemd or process" >&2; return 2;;
  esac
  if [[ $unit == 1 ]]; then echo systemd; return 0; fi
  if [[ $euid == 0 && -n $user ]]; then
    echo "d1h: running as root with D1H_SRV_USER=$user, but systemd or the d1set@ unit is missing: run install-systemd, or set D1H_SUPERVISOR=process on purpose" >&2
    return 2
  fi
  echo process
}
# d1h_argv_runs RUNNER SLOT ARG...: true when the argument list holds RUNNER immediately followed by SLOT, each as
# its own argument (not a substring of anything else).
d1h_argv_runs() {
  local runner=$1 slot=$2; shift 2
  while (( $# >= 2 )); do
    [[ $1 == "$runner" && $2 == "$slot" ]] && return 0
    shift
  done
  return 1
}
# d1h_lost_settings SUPERVISOR ENV_FILE NAME...: process mode starts the set from `env -i`, so D1H_* names that were
# set in the caller's environment reach it only through the settings file. True (and prints the names) when they
# would be lost: process mode, some NAME given, and no settings file.
d1h_lost_settings() {
  local sup=$1 file=$2; shift 2
  [[ $sup == process && -z $file && $# -gt 0 ]] || return 1
  echo "$*"
}
d1h_load_env() {
  local f=/etc/d1-hosting.env
  if [[ -n ${D1H_ENV_FILE:-} ]]; then
    if d1h_trusted_file "$D1H_ENV_FILE"; then f=$D1H_ENV_FILE
    else
      echo "d1h: D1H_ENV_FILE ($D1H_ENV_FILE) is not trusted (it must be a plain file, not a symlink, owned by root or by you, and not writable by group or others): refusing to start instead of falling back to defaults" >&2
      return 2
    fi
  fi
  if [[ -r $f ]]; then set -a; . "$f"; set +a; fi
}
# D1H_FUNCS_ONLY=1: define the functions above and stop (up uses them before any settings file exists).
if [[ ${D1H_FUNCS_ONLY:-} != 1 ]]; then
d1h_load_env || exit $?
# Where things live.
: "${D1H_ROOT:=/srv/d1}"                       # install root: releases/, current, run/, cache/, private/
: "${D1H_SLOTS_DIR:=$D1H_HERE}"                # these scripts, sessions/ and activities.allow
: "${D1H_FLAGS_DIR:=$D1H_SLOTS_DIR}"           # rollout flag files (store-lab.on ...); see README.md
: "${D1H_ACTIVITIES:=$D1H_SLOTS_DIR/activities.allow}"   # the relay reads the same file (--activities)
: "${D1H_STORE_ROOT:=/srv/d1-relay/store}"     # the relay's --store-root
: "${D1H_LOG_ROOT:=/srv/d1-relay/logs}"        # the relay's --log-root
: "${D1H_SESSION_MAP:=/srv/d1-relay/sessions}" # the relay's --session-map
: "${D1H_ENV_DIR:=/run/d1set}"                 # one <slot>.env (and <slot>.pid) per running set
: "${D1H_RUN_ROOT:=$D1H_ROOT/run}"             # slot<N>/ run folders
: "${D1H_RELEASES:=$D1H_ROOT/releases}"
: "${D1H_CURRENT:=$D1H_ROOT/current}"          # symlink to the release new sets start from
: "${D1H_PRIVATE:=$D1H_ROOT/private}"          # your own derived inputs (README.md, "Inputs you bring")
: "${D1H_CACHE_ROOT:=$D1H_ROOT/cache}"         # the activity host's sensor-frame cache
# Inputs you bring.
: "${D1H_EBOOT:=$D1H_ROOT/eboot/later-56578-eboot.elf}"
: "${D1H_MANIFEST:=$D1H_ROOT/manifests/later-56578-full_en.bin}"
: "${D1H_NODE:=$D1H_ROOT/node22/bin/node}"
: "${D1H_TIGER:=$D1H_ROOT/third-party/tiger}"
: "${D1H_BUNDLES:=$D1H_PRIVATE/bundles-56578-taskopts}"
# Behaviour.
: "${D1H_MAX_SLOTS:=32}"
: "${D1H_SUPERVISOR:=auto}"                    # auto | systemd | process
: "${D1H_SRV_USER:=}"                          # the account the servers run as (empty: whoever runs the scripts)
: "${D1H_SRV_GROUP:=$D1H_SRV_USER}"
: "${D1H_RELAY_USER:=}"                        # the relay's account, which owns the chat secret (empty: the owner of D1H_STORE_ROOT)
: "${D1H_REPORT_GROUP:=}"                      # group that may read the logs (empty: none set)
# Dev switches, all off by default; README.md ("Developing a change") says what each does.
: "${D1H_DEV_TESTERS:=}"                       # shell globs of tester ids that are dev keys
: "${D1H_DEV_ENV_FILE:=}"                      # D1_* lines laid over the rendered environment (dev keys)
: "${D1H_RESPONDER_BIN:=}"                     # alternate d1-responder (dev keys)
: "${D1H_ACTIVITY_HOST_BIN:=}"                 # alternate d1-activity-host (dev keys)
: "${D1H_ACTIVITY_HOST_ENV_FILE:=}"            # extra D1_* lines for the activity host only (dev keys)
: "${D1H_SCRIPTS_OVERRIDE_DIR:=}"              # <world>/ script folders that replace the release's (dev keys, or <world>/.testers)
: "${D1H_ITEMS_PORT:=8777}"                    # the port of a set's item manager (the relay's --items-port); used only with the items.on flag
: "${D1H_SCRIPTS_OPTIONAL:=0}"                 # 1 = a set starts without the script overlays when node/tiger/bundles are missing
export D1H_ROOT D1H_SLOTS_DIR D1H_FLAGS_DIR D1H_ACTIVITIES D1H_STORE_ROOT D1H_LOG_ROOT D1H_SESSION_MAP D1H_ENV_DIR \
  D1H_RUN_ROOT D1H_RELEASES D1H_CURRENT D1H_PRIVATE D1H_CACHE_ROOT D1H_EBOOT D1H_MANIFEST D1H_NODE D1H_TIGER D1H_BUNDLES \
  D1H_MAX_SLOTS D1H_SUPERVISOR D1H_SRV_USER D1H_SRV_GROUP D1H_RELAY_USER D1H_REPORT_GROUP D1H_DEV_TESTERS D1H_DEV_ENV_FILE \
  D1H_RESPONDER_BIN D1H_ACTIVITY_HOST_BIN D1H_ACTIVITY_HOST_ENV_FILE D1H_SCRIPTS_OVERRIDE_DIR D1H_SCRIPTS_OPTIONAL D1H_ITEMS_PORT

# d1h_is_dev TESTER: is this tester id one of D1H_DEV_TESTERS?
d1h_is_dev() {
  local g
  for g in $D1H_DEV_TESTERS; do
    # shellcheck disable=SC2053
    [[ $1 == $g ]] && return 0
  done
  return 1
}
# d1h_flag NAME: does the rollout flag file exist?
d1h_flag() { [[ -e $D1H_FLAGS_DIR/$1 ]]; }
# d1h_mkdir MODE OWNER-GROUP DIR: make a folder; set its owner only when the settings name one and we are root.
d1h_mkdir() {
  local mode=$1 grp=$2 dir=$3
  mkdir -p "$dir"; chmod "$mode" "$dir"
  if [[ $EUID -eq 0 && -n $D1H_SRV_USER ]]; then chown "$D1H_SRV_USER:${grp:-$D1H_SRV_GROUP}" "$dir"; fi
}
# d1h_supervisor: systemd or process (the fallback: a background process group with a pid file).
d1h_supervisor() {
  local unit=0
  if command -v systemctl >/dev/null 2>&1 && [[ -d /run/systemd/system ]] && systemctl cat d1set@0.service >/dev/null 2>&1; then unit=1; fi
  d1h_supervisor_pick "$D1H_SUPERVISOR" "$EUID" "$D1H_SRV_USER" "$unit"
}
# d1h_proc_start PID: field 22 of /proc/PID/stat (the start time), or nothing.
d1h_proc_start() {
  local st; st=$(cat "/proc/$1/stat" 2>/dev/null) || return 1
  st=${st##*) }          # drop "pid (comm) ": the comm may hold spaces and brackets
  set -- $st; echo "${20}"
}
# d1h_set_runner: the set runner d1-slot starts. D1H_SET_RUN_BIN (a stand-in for the tests) counts only together
# with D1H_TEST=1.
d1h_set_runner() {
  if [[ ${D1H_TEST:-} == 1 && -n ${D1H_SET_RUN_BIN:-} ]]; then echo "$D1H_SET_RUN_BIN"; else echo "$D1H_SLOTS_DIR/d1-set-run"; fi
}
# d1h_pidfile_live FILE SLOT: true only when FILE holds "pid starttime", that process is alive, its start time matches
# and its command line holds the set runner's full path followed by SLOT as its own argument. A stale file (pid
# reuse, a dead set) is removed and reported as not live. Prints the pid when live.
d1h_pidfile_live() {
  local f=$1 slot=$2 pid st argv=()
  [[ -e $f ]] || return 1
  read -r pid st < "$f" 2>/dev/null || true
  if [[ $pid =~ ^[0-9]+$ && -n $st && $(d1h_proc_start "$pid" 2>/dev/null) == "$st" ]] \
     && mapfile -d '' -t argv < "/proc/$pid/cmdline" 2>/dev/null \
     && d1h_argv_runs "$(d1h_set_runner)" "$slot" "${argv[@]}"; then
    echo "$pid"; return 0
  fi
  rm -f "$f"; return 1
}
# d1h_lock BASE: take an exclusive per-slot lock until this process exits. flock when it exists (fd 9, so start the
# set with 9>&-), else a mkdir lock (BASE.lockd, with the owner's pid so a dead owner's lock is taken over). Waits
# D1H_LOCK_WAIT seconds (default 30). D1H_LOCK_MODE=mkdir forces the fallback, tests only (with D1H_TEST=1).
d1h_lock() {
  local base=$1 wait=${D1H_LOCK_WAIT:-30} i owner
  if command -v flock >/dev/null 2>&1 && ! [[ ${D1H_TEST:-} == 1 && ${D1H_LOCK_MODE:-} == mkdir ]]; then
    exec 9>"$base.lock" || return 1
    flock -w "$wait" 9 || { echo "d1h: could not lock $base.lock within ${wait}s (another start or stop of this slot is running)" >&2; return 1; }
    return 0
  fi
  for (( i = 0; i < wait * 10; i++ )); do
    if mkdir "$base.lockd" 2>/dev/null; then
      echo $$ > "$base.lockd/pid"; D1H_LOCKD=$base.lockd; trap 'rm -rf "$D1H_LOCKD"' EXIT; return 0
    fi
    owner=$(cat "$base.lockd/pid" 2>/dev/null || true)
    [[ $owner =~ ^[0-9]+$ ]] && ! kill -0 "$owner" 2>/dev/null && rm -rf "$base.lockd"
    sleep 0.1
  done
  echo "d1h: could not lock $base.lockd within ${wait}s (another start or stop of this slot is running)" >&2
  return 1
}
fi   # D1H_FUNCS_ONLY
