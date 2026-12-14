#!/bin/bash
set -eux

# Runs the multi-API example module under viam-server and exercises it with its client.
# Run from the repository root after `cmake --install build`, which puts the example binaries in
# build/install/bin. Requires a viam-server with multi-API resource support.

SERVER_PORT=8080

viam-server -version

echo "Starting viam-server..."
TICKS_PER_ROTATION=100 envsubst < etc/module_test/multi_config.json.in > multi_config.json
viam-server -allow-insecure-creds --config multi_config.json &
SERVER_PID=$!

if ! ps -p $SERVER_PID; then
    echo "viam-server never started"
    exit 1
fi

cleanup() {
    echo "Cleaning up..."
    kill $SERVER_PID
    wait $SERVER_PID 2>/dev/null
    echo "viam-server process $SERVER_PID closed"
}

trap cleanup EXIT

for i in {1..5}; do
    if lsof -i ":$SERVER_PORT" | grep -q 'LISTEN'; then
        CONNECTED=1
        break
    fi
    sleep 5
done

if [[  -z "${CONNECTED-}" ]]; then
    echo "Reached timeout waiting for viam-server to start"
    exit 1
fi

echo "viam-server is now running on port $SERVER_PORT."

# viam-server applies a rewritten config file asynchronously, so retry until the client sees it.
run_client_until_success() {
    for i in {1..10}; do
        if ./build/install/bin/multi_module_client "$@"; then
            return 0
        fi
        sleep 3
    done
    return 1
}

./build/install/bin/multi_module_client 100

echo "Removing the resource..."
envsubst < etc/module_test/multi_config_removed.json.in > multi_config.json
run_client_until_success absent

echo "Adding the resource back with a different config..."
TICKS_PER_ROTATION=200 envsubst < etc/module_test/multi_config.json.in > multi_config.json
run_client_until_success 200
