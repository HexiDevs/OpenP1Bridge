#!/usr/bin/env bash
#
# Run a local MQTT broker with a web UI for OpenP1Bridge development.
#
# Starts EMQX in Docker, bound to all interfaces so the ESP32 and other devices
# on your LAN can connect:
#
#   - 1883  MQTT            (the broker the firmware connects to)
#   - 8083  MQTT/WebSocket  (for browser-based clients)
#   - 18083 dashboard UI    (watch clients, subscriptions and live messages)
#
# By default the broker runs in the foreground and is stopped when this script
# exits (Ctrl-C, or closing the Zed task), so the server lifetime matches the
# task. Use --detach to keep it running in the background instead.
#
# Anonymous clients are allowed, matching the firmware default topic prefix
# `p1bridge`. The dashboard login is admin / public on first run; EMQX asks you
# to change it.
#
# Usage:
#   bash scripts/mqtt-server.sh              Run in the foreground.
#   bash scripts/mqtt-server.sh --open       Also open the dashboard.
#   bash scripts/mqtt-server.sh --detach     Run in the background.
#   bash scripts/mqtt-server.sh --stop       Stop and remove the container.
#
set -euo pipefail

IMAGE="emqx/emqx:5.8.3"

OPEN=false
DETACH=false
FOLLOW=false
STOP=false

usage() {
	cat <<'EOF'
Usage: bash scripts/mqtt-server.sh [options]

Starts an EMQX MQTT broker in Docker with its web dashboard, both reachable
from your local network. By default it runs in the foreground and is torn down
when this script stops; pass --detach to keep it running in the background.

Options:
  -o, --open       Open the dashboard in the default web browser.
  -d, --detach     Run the broker in the background instead of the foreground.
  -f, --logs       With --detach, follow the broker logs after starting.
  -s, --stop       Stop and remove the broker container, then exit.
  -h, --help       Show this help.

Environment:
  MQTT_PORT        MQTT port (default 1883).
  WS_PORT          MQTT/WebSocket port (default 8083).
  DASHBOARD_PORT   Dashboard UI port (default 18083).
  CONTAINER        Docker container name (default emqx).
EOF
}

while [[ $# -gt 0 ]]; do
	case "$1" in
	-o | --open)
		OPEN=true
		shift
		;;
	-d | --detach)
		DETACH=true
		shift
		;;
	-f | --logs)
		FOLLOW=true
		shift
		;;
	-s | --stop)
		STOP=true
		shift
		;;
	-h | --help)
		usage
		exit 0
		;;
	*)
		echo "Unknown argument: $1" >&2
		usage >&2
		exit 1
		;;
	esac
done

MQTT_PORT="${MQTT_PORT:-1883}"
WS_PORT="${WS_PORT:-8083}"
DASHBOARD_PORT="${DASHBOARD_PORT:-18083}"
CONTAINER="${CONTAINER:-emqx}"

if ! command -v docker >/dev/null 2>&1; then
	echo "Docker is required but was not found in PATH." >&2
	exit 1
fi

if ! docker info >/dev/null 2>&1; then
	echo "The Docker daemon is not running. Start it and try again." >&2
	exit 1
fi

if [[ "$STOP" == true ]]; then
	if docker ps -a --format '{{.Names}}' | grep -qx "$CONTAINER"; then
		docker rm -f "$CONTAINER" >/dev/null
		echo "Stopped and removed container '$CONTAINER'."
	else
		echo "No container named '$CONTAINER' is running."
	fi
	exit 0
fi

# First non-loopback IPv4 address, used for the printed URLs.
detect_lan_ip() {
	local ip
	ip="$(ip route get 1.1.1.1 2>/dev/null | awk '{for (i = 1; i <= NF; i++) if ($i == "src") {print $(i + 1); exit}}')"
	if [[ -z "$ip" ]]; then
		ip="$(hostname -I 2>/dev/null | awk '{print $1}')"
	fi
	printf '%s' "${ip:-127.0.0.1}"
}

lan_ip="$(detect_lan_ip)"
dashboard_url="http://${lan_ip}:${DASHBOARD_PORT}"

port_args=(-p "$MQTT_PORT:1883" -p "$WS_PORT:8083" -p "$DASHBOARD_PORT:18083")
volume_args=(-v "$CONTAINER-data:/opt/emqx/data" -v "$CONTAINER-log:/opt/emqx/log")

# Poll the dashboard until it answers or the deadline passes.
wait_for_dashboard() {
	local deadline="$1" pid="${2:-}"
	echo -n "Waiting for the dashboard"
	while true; do
		if curl -sf -o /dev/null "$dashboard_url/"; then
			echo " ready."
			return 0
		fi
		if [[ -n "$pid" ]] && ! kill -0 "$pid" 2>/dev/null; then
			echo
			echo "The broker exited before the dashboard came up." >&2
			return 1
		fi
		if [[ "$SECONDS" -ge "$deadline" ]]; then
			echo
			echo "Dashboard did not become ready in time. Check 'docker logs $CONTAINER'." >&2
			return 1
		fi
		echo -n "."
		sleep 1
	done
}

open_dashboard() {
	if command -v xdg-open >/dev/null 2>&1; then
		xdg-open "$dashboard_url" >/dev/null 2>&1 &
	elif command -v open >/dev/null 2>&1; then
		open "$dashboard_url" >/dev/null 2>&1 &
	else
		echo "No browser opener found; open ${dashboard_url} manually."
	fi
}

print_info() {
	echo
	echo "MQTT broker     mqtt://${lan_ip}:${MQTT_PORT}   (also localhost:${MQTT_PORT})"
	echo "MQTT/WebSocket  ws://${lan_ip}:${WS_PORT}"
	echo "Dashboard UI    ${dashboard_url}   (login admin / public)"
	echo
	echo "Point the device's mqttBroker setting at ${lan_ip}, topic prefix p1bridge."
	echo "In the dashboard, use Tools -> WebSocket Client to watch p1bridge/# live."
}

if [[ "$DETACH" == true ]]; then
	state="$(docker inspect -f '{{.State.Status}}' "$CONTAINER" 2>/dev/null || true)"
	case "$state" in
	running)
		echo "Broker container '$CONTAINER' is already running."
		;;
	paused | restarting | created | exited)
		echo "Starting existing broker container '$CONTAINER'..."
		docker start "$CONTAINER" >/dev/null
		;;
	"")
		echo "Creating broker container '$CONTAINER' from $IMAGE..."
		docker run -d \
			--name "$CONTAINER" \
			--restart unless-stopped \
			"${port_args[@]}" \
			"${volume_args[@]}" \
			"$IMAGE" >/dev/null
		;;
	*)
		echo "Container '$CONTAINER' is in unexpected state '$state'." >&2
		exit 1
		;;
	esac

	SECONDS=0
	wait_for_dashboard 30 || true
	print_info

	if [[ "$OPEN" == true ]]; then
		open_dashboard
	fi

	if [[ "$FOLLOW" == true ]]; then
		echo
		echo "Following broker logs (Ctrl-C to stop)..."
		exec docker logs -f "$CONTAINER"
	fi
	exit 0
fi

# Foreground mode: attach to the broker and tear it down when this script stops.
# Remove any leftover container so the name is free.
if docker ps -a --format '{{.Names}}' | grep -qx "$CONTAINER"; then
	docker rm -f "$CONTAINER" >/dev/null
fi

docker_pid=""
cleanup() {
	trap - EXIT INT TERM HUP
	docker rm -f "$CONTAINER" >/dev/null 2>&1 || true
	if [[ -n "$docker_pid" ]]; then
		kill "$docker_pid" >/dev/null 2>&1 || true
	fi
}
trap cleanup EXIT INT TERM HUP

echo "Starting broker '$CONTAINER' (close this task or press Ctrl-C to stop)..."
docker run --rm \
	--name "$CONTAINER" \
	"${port_args[@]}" \
	"${volume_args[@]}" \
	"$IMAGE" &
docker_pid=$!

SECONDS=0
wait_for_dashboard 30 "$docker_pid" || true
print_info

if [[ "$OPEN" == true ]]; then
	open_dashboard
fi

# Block until the broker stops (Ctrl-C, closing the task, or a crash).
wait "$docker_pid" || true
