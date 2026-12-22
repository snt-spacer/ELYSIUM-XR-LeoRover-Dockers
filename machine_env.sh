# Per-machine settings for every container's docker_run.sh (sourced, not run).
#
# Each value comes from the repo-root .env file (untracked, template: .env.example) if it is
# set there, otherwise from this terminal's environment (~/.bashrc). .env is read, not executed.
#
#   ROS_NAMESPACE   .env, else $ROS_NAMESPACE          'lander' or the rover's name (leo06, ...)
#   ROS_DOMAIN_ID   .env, else $ROS_DOMAIN_ID
#   ROLE            .env, else 'lander' if the namespace is 'lander', otherwise 'rover'
#
# A docker_run.sh that needs more (e.g. LIDAR_IP) calls machine_value / machine_require itself.
# Every resolved value is exported, so the docker_run.sh passes it on with --env as before.

MACHINE_ENV_FILE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/.env"
MACHINE_SUMMARY=""

machine_env_get() {   # value of KEY in .env (last one wins; surrounding quotes stripped)
    [ -f "${MACHINE_ENV_FILE}" ] || return 0
    sed -n "s/^[[:space:]]*$1[[:space:]]*=[[:space:]]*//p" "${MACHINE_ENV_FILE}" | tail -n 1 \
        | sed "s/[[:space:]]*\$//; s/^[\"']//; s/[\"']\$//"
}

# machine_value KEY FALLBACK LABEL: sets and exports KEY from .env, else FALLBACK (labelled LABEL).
machine_value() {
    local key="$1" fallback="$2" label="$3" value source
    value="$(machine_env_get "${key}")"
    if [ -n "${value}" ]; then
        source=".env"
    elif [ -n "${fallback}" ]; then
        value="${fallback}"; source="${label}"
    else
        source="unset"
    fi
    export "${key}=${value}"
    MACHINE_SUMMARY="${MACHINE_SUMMARY:+${MACHINE_SUMMARY}, }${key}=${value} (${source})"
}

# machine_require KEY HINT: stop with a message if KEY is empty.
machine_require() {
    if [ -z "${!1}" ]; then
        echo "No $1: $2" >&2
        exit 1
    fi
}

machine_value ROS_NAMESPACE "${ROS_NAMESPACE}" "\$ROS_NAMESPACE"
machine_value ROS_DOMAIN_ID "${ROS_DOMAIN_ID}" "\$ROS_DOMAIN_ID"
machine_require ROS_NAMESPACE "export it in ~/.bashrc ('lander' or the rover's name) or set it in ${MACHINE_ENV_FILE}."
machine_require ROS_DOMAIN_ID "export it in ~/.bashrc or set it in ${MACHINE_ENV_FILE}."
if [ "${ROS_NAMESPACE}" = "lander" ]; then
    machine_value ROLE lander "from namespace"
else
    machine_value ROLE rover "from namespace"
fi
case "${ROLE}" in
    lander|rover) ;;
    *) echo "ROLE='${ROLE}' in ${MACHINE_ENV_FILE}: must be 'lander' or 'rover'." >&2; exit 1 ;;
esac

# The ELYSIUM-XR containers build_all.sh / run_all.sh handle on this machine, in start order,
# as <folder>:<container name>.
machine_containers() {
    if [ "${ROLE}" = "lander" ]; then
        echo "zenoh_docker:zenoh_router
lander_description_zenoh_docker:lander_description_zenoh
livox_docker_zenoh:mid_360_zenoh
rtabmap_livox_docker_zenoh:rtabmap_zenoh"
    else
        echo "zenoh_docker:zenoh_router
leorover_description_zenoh_docker:leorover_description_zenoh
livox_docker_zenoh:mid_360_zenoh
rtabmap_livox_docker_zenoh:rtabmap_zenoh
zenoh_to_fastrtps_docker:zenoh_to_fastrtps"
    fi
}
