#!/bin/bash
# Fetch pinned third-party sources into third_party/ (git-ignored, never committed).
set -euo pipefail
cd "$(dirname "$0")/.."; mkdir -p third_party
get() { # name url commit
  [ "$(git -C third_party/$1 rev-parse HEAD 2>/dev/null)" = "$3" ] && return
  rm -rf "third_party/$1"; git init -q "third_party/$1"
  git -C "third_party/$1" fetch -q --depth 1 "$2" "$3"; git -C "third_party/$1" checkout -q FETCH_HEAD
}
get mgs_reversing https://github.com/FoxdieTeam/mgs_reversing 727e2432a6b928fb59698123c6b7c6c85f1c129e
get PsyCross https://github.com/OpenDriver2/PsyCross 20a3af486d01b494075f0e1fe3a473972f16128c
