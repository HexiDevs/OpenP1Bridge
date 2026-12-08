#!/usr/bin/env bash
#
# Run a local MQTT broker with a simple live web viewer for OpenP1Bridge.
#
# Starts Mosquitto in Docker plus a static page that shows topics and messages
# live, all bound to every interface so the ESP32 and other LAN devices work:
#
#   - 1883  MQTT            (the broker the firmware connects to)
#   - 8083  MQTT/WebSocket  (the viewer talks to the broker over this)
#   - 8000  Web viewer      (open in a browser)
#
# By default everything runs tied to this script and is stopped when it exits
# (Ctrl-C, or closing the Zed task). Use --detach to keep it running in the
# background instead.
#
# Anonymous clients are allowed, matching the firmware default topic prefix
# `p1bridge`.
#
# Usage:
#   bash scripts/mqtt-server.sh              Run in the foreground.
#   bash scripts/mqtt-server.sh --open       Also open the viewer.
#   bash scripts/mqtt-server.sh --detach     Run in the background.
#   bash scripts/mqtt-server.sh --stop       Stop the broker and viewer.
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MQTT_DIR="$SCRIPT_DIR/mqtt"
CONF_FILE="$MQTT_DIR/mosquitto.conf"
VIEWER_DIR="$MQTT_DIR/viewer"

IMAGE="eclipse-mosquitto:2"

OPEN=false
DETACH=false
STOP=false

usage() {
	cat <<'EOF'
Usage: bash scripts/mqtt-server.sh [options]

Starts a Mosquitto MQTT broker in Docker with a simple web viewer, both
reachable from your local network. By default it runs in the foreground and is
torn down when this script stops; pass --detach to keep it running in the
background.

Options:
  -o, --open       Open the viewer in the default web browser.
  -d, --detach     Run in the background instead of the foreground.
  -s, --stop       Stop the broker and viewer, then exit.
  -h, --help       Show this help.

Environment:
  MQTT_PORT        MQTT port (default 1883).
  WS_PORT          MQTT/WebSocket port (default 8083).
  VIEWER_PORT      Web viewer port (default 8088).
  CONTAINER        Docker container name (default mosquitto).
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
VIEWER_PORT="${VIEWER_PORT:-8088}"
CONTAINER="${CONTAINER:-mosquitto}"

RUNTIME_DIR="${XDG_RUNTIME_DIR:-/tmp}/openp1bridge-mqtt"
VIEWER_PID_FILE="$RUNTIME_DIR/viewer.pid"
VIEWER_LOG="$RUNTIME_DIR/viewer.log"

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
viewer_url="http://${lan_ip}:${VIEWER_PORT}"

viewer_pid=""

stop_viewer() {
	if [[ -n "$viewer_pid" ]]; then
		kill "$viewer_pid" >/dev/null 2>&1 || true
		viewer_pid=""
	fi
	if [[ -f "$VIEWER_PID_FILE" ]]; then
		local pid
		pid="$(cat "$VIEWER_PID_FILE" 2>/dev/null || true)"
		if [[ -n "$pid" ]]; then
			kill "$pid" >/dev/null 2>&1 || true
		fi
		rm -f "$VIEWER_PID_FILE"
	fi
}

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
		echo "Stopped and removed broker container '$CONTAINER'."
	else
		echo "No container named '$CONTAINER' is running."
	fi
	stop_viewer
	echo "Viewer stopped."
	exit 0
fi

if [[ ! -f "$CONF_FILE" ]]; then
	echo "Missing broker config: $CONF_FILE" >&2
	exit 1
fi

if [[ ! -f "$VIEWER_DIR/index.html" ]]; then
	echo "Missing viewer page: $VIEWER_DIR/index.html" >&2
	exit 1
fi

if ! command -v python3 >/dev/null 2>&1; then
	echo "python3 is required to serve the viewer but was not found in PATH." >&2
	exit 1
fi

mkdir -p "$RUNTIME_DIR"

port_args=(-p "$MQTT_PORT:1883" -p "$WS_PORT:8083")
conf_args=(-v "$CONF_FILE:/mosquitto/config/mosquitto.conf:ro")

# A port is taken if a TCP connection to it succeeds.
port_in_use() {
	(exec 3<>"/dev/tcp/127.0.0.1/$1") 2>/dev/null
}

# Drop a viewer left over from a previous run, then make sure the port is free
# before touching the broker, so we never show a page from another program.
stop_viewer
if port_in_use "$VIEWER_PORT"; then
	echo "Port $VIEWER_PORT is already in use (something else is listening there)." >&2
	echo "Re-run with VIEWER_PORT set to a free port, for example VIEWER_PORT=8099." >&2
	exit 1
fi

start_viewer() {
	stop_viewer
	python3 -m http.server "$VIEWER_PORT" --bind 0.0.0.0 --directory "$VIEWER_DIR" >"$VIEWER_LOG" 2>&1 &
	viewer_pid=$!
	echo "$viewer_pid" >"$VIEWER_PID_FILE"
}

# Poll a TCP port until it accepts a connection or the deadline passes.
wait_for_port() {
	local port="$1" deadline="$2"
	echo -n "Waiting for broker on port ${port}"
	while true; do
		if (exec 3<>"/dev/tcp/127.0.0.1/$port") 2>/dev/null; then
			echo " up."
			return 0
		fi
		if [[ "$SECONDS" -ge "$deadline" ]]; then
			echo
			echo "Broker did not start in time. Check 'docker logs $CONTAINER'." >&2
			return 1
		fi
		echo -n "."
		sleep 1
	done
}

wait_for_viewer() {
	local deadline="$1"
	echo -n "Waiting for viewer"
	while true; do
		if curl -sf -o /dev/null "$viewer_url/"; then
			echo " up."
			return 0
		fi
		if [[ -n "$viewer_pid" ]] && ! kill -0 "$viewer_pid" 2>/dev/null; then
			echo
			echo "Viewer exited before it was ready. See $VIEWER_LOG." >&2
			return 1
		fi
		if [[ "$SECONDS" -ge "$deadline" ]]; then
			echo
			echo "Viewer did not start in time. See $VIEWER_LOG." >&2
			return 1
		fi
		echo -n "."
		sleep 1
	done
}

open_viewer() {
	if command -v xdg-open >/dev/null 2>&1; then
		xdg-open "$viewer_url" >/dev/null 2>&1 &
	elif command -v open >/dev/null 2>&1; then
		open "$viewer_url" >/dev/null 2>&1 &
	else
		echo "No browser opener found; open ${viewer_url} manually."
	fi
}

print_info() {
	echo
	echo "MQTT broker     mqtt://${lan_ip}:${MQTT_PORT}   (also localhost:${MQTT_PORT})"
	echo "MQTT/WebSocket  ws://${lan_ip}:${WS_PORT}"
	echo "Viewer          ${viewer_url}"
	echo
	echo "Point the device's mqttBroker setting at ${lan_ip}, topic prefix p1bridge."
	echo "The viewer auto-connects to ${lan_ip} and watches p1bridge/#."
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
			"${conf_args[@]}" \
			"$IMAGE" >/dev/null
		;;
	*)
		echo "Container '$CONTAINER' is in unexpected state '$state'." >&2
		exit 1
		;;
	esac

	SECONDS=0
	wait_for_port "$MQTT_PORT" 30 || true
	start_viewer
	wait_for_viewer 15 || true
	print_info

	if [[ "$OPEN" == true ]]; then
		open_viewer
	fi
	exit 0
fi

# Foreground mode: attach to the broker and tear everything down on exit.
if docker ps -a --format '{{.Names}}' | grep -qx "$CONTAINER"; then
	docker rm -f "$CONTAINER" >/dev/null
fi

broker_pid=""
cleanup() {
	trap - EXIT INT TERM HUP
	stop_viewer
	docker rm -f "$CONTAINER" >/dev/null 2>&1 || true
	if [[ -n "$broker_pid" ]]; then
		kill "$broker_pid" >/dev/null 2>&1 || true
	fi
}
trap cleanup EXIT INT TERM HUP

echo "Starting broker '$CONTAINER' (close this task or press Ctrl-C to stop)..."
docker run --rm \
	--name "$CONTAINER" \
	"${port_args[@]}" \
	"${conf_args[@]}" \
	"$IMAGE" &
broker_pid=$!

SECONDS=0
wait_for_port "$MQTT_PORT" 30 || true
start_viewer
wait_for_viewer 15 || true
print_info

if [[ "$OPEN" == true ]]; then
	open_viewer
fi

# Block until the broker stops (Ctrl-C, closing the task, or a crash).
wait "$broker_pid" || true
