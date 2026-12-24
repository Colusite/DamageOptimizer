#!/bin/bash
# Puts the newest version from GitHub on the server, restarts the website and checks that it answers.
#
# On the server: sudo bash /opt/damage-optimiser/server/update.sh
#
# Changes made to the program's files on the server are lost. The API key, the saved prices and the Caddyfile with your
# domain stay as they are.
set -euo pipefail

FOLDER=/opt/damage-optimiser
SERVICE=damage-optimiser
PAGE=http://127.0.0.1:4880/
TRIES=30        # one a second

answers() {
    for ((n = 0; n < TRIES; n += 1)); do
        if curl --silent --fail --output /dev/null "$PAGE"; then return 0; fi
        sleep 1
    done
    return 1
}

# In a function, so that bash has read all of it before Git replaces this file
main() {
    if [[ $EUID -ne 0 ]]; then
        echo 'Put sudo in front of the command.'
        exit 1
    fi
    cd "$FOLDER"

    local old new
    old=$(git rev-parse --short HEAD)
    git fetch --quiet origin
    git reset --quiet --hard '@{upstream}'
    new=$(git rev-parse --short HEAD)

    cp "server/$SERVICE.service" /etc/systemd/system/
    systemctl daemon-reload
    systemctl restart "$SERVICE"

    if ! answers; then
        journalctl --unit "$SERVICE" --lines 20 --no-pager
        echo
        echo "The website does not answer. Its last messages are above. To go back to the version from before:"
        echo "sudo git -C $FOLDER reset --hard $old && sudo systemctl restart $SERVICE"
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

main
