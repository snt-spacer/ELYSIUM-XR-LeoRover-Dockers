#!/usr/bin/env bash
# Starts the ELYSIUM-XR containers this machine runs (rover or lander, see machine_env.sh), in
# order, each with its own docker/docker_run.sh (so .env and ~/.bashrc are used as usual).
# The Zenoh router goes first, and the others start once it listens. Containers that are
# already running are left alone.

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${ROOT}/machine_env.sh" || exit 1
echo "${MACHINE_SUMMARY}"

running() { [ "$(docker inspect -f '{{.State.Running}}' "$1" 2>/dev/null)" = "true" ]; }

FAILED=""
for entry in $(machine_containers); do
    folder="${entry%%:*}"
    name="${entry#*:}"
    if running "${name}"; then
        echo "== ${name}: already running"
        continue
    fi
    echo "== ${name}"
    # docker_run.sh mounts ${PWD}/.., so it must run from its docker/ folder
    (cd "${ROOT}/${folder}/docker" && bash ./docker_run.sh) 2>&1 | sed 's/\x1b\[[0-9;]*m//g' | grep -v '^docker run\|^ *--\|^[0-9a-f]\{64\}$' | sed 's/^/   /'
    sleep 2
    if ! running "${name}"; then
        echo "   NOT RUNNING: ${name} exited right away (its logs are gone: the container uses --rm)." >&2
        FAILED="${FAILED} ${name}"
        continue
    fi
    if [ "${name}" = "zenoh_router" ]; then
        # the other containers' nodes connect to tcp/localhost:7447 at start-up
        for _ in $(seq 20); do
            ss -ltn 2>/dev/null | grep -q ':7447 ' && break
            sleep 1
        done
        ss -ltn 2>/dev/null | grep -q ':7447 ' && echo "   router listening on 7447" || echo "   router not listening on 7447 yet: continuing anyway" >&2
    fi
done

echo
docker ps --format '  {{.Names}}\t{{.Status}}'
if [ -n "${FAILED}" ]; then
    echo "Not running:${FAILED}" >&2
    exit 1
fi
