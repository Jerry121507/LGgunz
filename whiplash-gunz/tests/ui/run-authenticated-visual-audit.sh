#!/usr/bin/env bash
set -euo pipefail

script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
server_dir=${GUNZ_MATCHSERVER_DIR:-/workspace/ogz-server}
server_log="$script_dir/artifacts/matchserver.log"
credentials_file=${GUNZ_TEST_CREDENTIALS_FILE:-"$script_dir/.env.local"}

# Local test credentials live in a git-ignored file (tests/ui/.env.local by default).
# Values defined there override the environment; without the file, the variables
# must already be set so CI and one-off accounts remain possible.
if [[ -f "$credentials_file" ]]; then
    # shellcheck disable=SC1090
    source "$credentials_file"
fi

if [[ -z ${GUNZ_TEST_ID:-} || -z ${GUNZ_TEST_PASSWORD:-} ]]; then
    echo "Set GUNZ_TEST_ID and GUNZ_TEST_PASSWORD, or create $credentials_file." >&2
    exit 2
fi

(cd "$server_dir" && ./MatchServer-ws) >"$server_log" 2>&1 &
server_pid=$!
cleanup() {
    kill "$server_pid" 2>/dev/null || true
    wait "$server_pid" 2>/dev/null || true
}
trap cleanup EXIT

for _ in {1..50}; do
    if grep -q 'WebSocketListener started on port 6032' "$server_log"; then
        npm run authenticated-visual-audit:client
        exit $?
    fi
    sleep 0.1
done

echo 'MatchServer-ws did not open port 6032.' >&2
exit 1
