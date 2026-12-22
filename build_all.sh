#!/usr/bin/env bash
# Builds the images of the ELYSIUM-XR containers this machine runs (rover or lander, see
# machine_env.sh) and stops at the first failed build.
#
#   bash ./build_all.sh            normal build (cached layers are reused)
#   bash ./build_all.sh --fresh    --pull --no-cache: newest base image and packages
#                                  (use it to bring every machine to the same Zenoh version)

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
FRESH=""
case "$1" in
    "") ;;
    --fresh) FRESH="--pull --no-cache" ;;
    *) echo "Usage: bash ./build_all.sh [--fresh]" >&2; exit 1 ;;
esac

source "${ROOT}/machine_env.sh" || exit 1
echo "${MACHINE_SUMMARY}"

BUILT=""
START_ALL=${SECONDS}
for entry in $(machine_containers); do
    folder="${entry%%:*}"
    dir="${ROOT}/${folder}/docker"
    tag="$(grep -o 'local/[^" ]*' "${dir}/docker_build.sh" | head -n 1)"
    if [ -z "${tag}" ]; then
        echo "No image tag found in ${dir}/docker_build.sh." >&2
        exit 1
    fi
    echo
    echo "== ${folder}: docker build ${FRESH:+${FRESH} }--tag ${tag} ."
    start=${SECONDS}
    if ! (cd "${dir}" && docker build ${FRESH} --tag "${tag}" .); then
        echo
        echo "FAILED: ${folder} (after $((SECONDS - start)) s). Built before it:${BUILT:- none}." >&2
        echo "An apt-get step failing with exit code 100 is usually a download problem: run again." >&2
        exit 1
    fi
    BUILT="${BUILT} ${folder}"
    echo "== ${folder}: done in $((SECONDS - start)) s"
done
echo
echo "All built in $((SECONDS - START_ALL)) s:${BUILT}"
