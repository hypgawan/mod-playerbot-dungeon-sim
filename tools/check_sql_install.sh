#!/usr/bin/env bash
# Replays the module's SQL updates in file-name order (the order AzerothCore's updater uses) on a
# throwaway database, TWICE: a fresh install must work, and so must a re-run of every file.
# Also rejects `USE <database>` lines, which would break on any server whose DB is named differently.
#
# Usage: MYSQL_CMD="mysql -uroot -p..." bash tools/check_sql_install.sh     (MYSQL_CMD defaults to `mysql`)
set -euo pipefail

MYSQL_CMD=${MYSQL_CMD:-mysql}
ROOT=$(cd "$(dirname "$0")/.." && pwd)

if grep -rnE '^[[:space:]]*USE[[:space:]]' "$ROOT/data/sql"; then
    echo "ERROR: hard-coded USE statement found above; SQL files must not select a database"
    exit 1
fi

replay() {
    local db=$1 dir=$2 setup=$3
    $MYSQL_CMD -e "DROP DATABASE IF EXISTS \`$db\`; CREATE DATABASE \`$db\`;"
    if [ -n "$setup" ]; then $MYSQL_CMD "$db" -e "$setup"; fi
    local pass f out
    for pass in 1 2; do
        for f in $(ls "$dir"/*.sql | sort); do
            if ! out=$($MYSQL_CMD "$db" < "$f" 2>&1); then
                echo "ERROR (pass $pass): $f"
                echo "$out" | head -5
                $MYSQL_CMD -e "DROP DATABASE IF EXISTS \`$db\`;" || true
                return 1
            fi
        done
    done
    $MYSQL_CMD -e "DROP DATABASE \`$db\`;"
    echo "OK: ${dir#"$ROOT"/} applies on a fresh database, twice"
}

replay dsim_check_characters "$ROOT/data/sql/db-characters/updates" ""
# The world updates register chat commands, so the stock `command` table must exist.
replay dsim_check_world "$ROOT/data/sql/db-world/updates" \
    "CREATE TABLE command (name VARCHAR(50) NOT NULL PRIMARY KEY, security TINYINT UNSIGNED NOT NULL DEFAULT 0, help LONGTEXT);"
