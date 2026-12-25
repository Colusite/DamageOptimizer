#!/bin/bash
# Puts the newest version from GitHub on the server, restarts the website and checks that it answers. If it doesn't, the
# version from before comes back.
#
# On the server: sudo bash /opt/damage-optimiser/server/update.sh
# damage-optimiser-update.timer runs it every 5 minutes with --if-new. That only does something when there is a version
# it hasn't tried yet.
#
# Changes made to the program's files on the server are lost. The API key, the saved prices and links, and the Caddyfile with your
# domain stay as they are.
set -euo pipefail

FOLDER=/opt/damage-optimiser
SERVICE=damage-optimiser
UNITS=/etc/systemd/system/
LOCK=/run/damage-optimiser-update.lock
BROKEN=refs/damage-optimiser/broken     # the last version that didn't start
PAGE=http://127.0.0.1:4880/
TRIES=30        # one a second

answers() {
    for ((n = 0; n < TRIES; n += 1)); do
        if curl --silent --fail --output /dev/null "$PAGE"; then return 0; fi
        sleep 1
    done
    return 1
}

start() {
    cp "server/$SERVICE"* "$UNITS" && systemctl daemon-reload && systemctl restart "$SERVICE" && answers
}

# In a function, so that bash has read all of it before Git replaces this file
main() {
    if [[ $EUID -ne 0 ]]; then
        echo 'Put sudo in front of the command.'
        exit 1
    fi
    cd "$FOLDER"
    exec 9> "$LOCK"
    flock 9     # waits for an update that is already running

    local old new
    git fetch --quiet origin
    old=$(git rev-parse --short HEAD)
    new=$(git rev-parse --short '@{upstream}')
    if [[ ${1:-} == --if-new && ($new == "$old" || $new == "$(git rev-parse --short --verify --quiet "$BROKEN")") ]]; then return; fi

    git reset --quiet --hard "$new"
    if ! start; then
        journalctl --unit "$SERVICE" --lines 20 --no-pager
        echo
        echo "The website does not answer with $new. Its last messages are above."
        if [[ $old == "$new" ]]; then exit 1; fi
        git reset --quiet --hard "$old"
        if start; then
            git update-ref "$BROKEN" "$new"
            echo "It is running again with $old, the version from before."
        else
            echo "It does not answer with $old either, the version from before."
        fi
        exit 1
    fi

    if [[ $old == "$new" ]]; then
        echo "The website is running. $new was already the newest version."
        return
    fi
    echo "The website is running, updated from $old to $new."
    if ! git diff --quiet "$old" "$new" -- server/Caddyfile; then
        echo 'server/Caddyfile has changed. Copy it to /etc/caddy/Caddyfile again and put your domain into it.'
    fi
}

main "$@"
