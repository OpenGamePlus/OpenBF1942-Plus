#!/usr/bin/env bash
# OpenBF1942-Plus server: original Battlefield 1942 clients and our own window can join it.
#   ./server.sh                     Berlin, conquest with bots
#   ./server.sh <level> [options]   e.g. ./server.sh El_Alamein --max-players 32 --time-limit 20
exec "$(dirname -- "$(readlink -f -- "$0")")/play.sh" --server "$@"
