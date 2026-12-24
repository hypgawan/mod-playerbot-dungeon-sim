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

# files of the given directories in the order AzerothCore's updater applies them: by file name only
files_of() {
    local d
    for d in "$@"; do ls "$d"/*.sql 2>/dev/null; done | awk -F/ '{print $NF "\t" $0}' | sort | cut -f2
}

schema_of() {
    $MYSQL_CMD -N "$1" -e "SELECT table_name, column_name, column_type, is_nullable, column_default \
        FROM information_schema.columns WHERE table_schema = '$1' AND table_name <> 'command' \
        ORDER BY table_name, column_name"
}

replay() {
    local db=$1 setup=$2 keep=$3
    shift 3
    $MYSQL_CMD -e "DROP DATABASE IF EXISTS \`$db\`; CREATE DATABASE \`$db\`;"
    if [ -n "$setup" ]; then $MYSQL_CMD "$db" -e "$setup"; fi
    local pass f out
    for pass in 1 2; do
        for f in $(files_of "$@"); do
            if ! out=$($MYSQL_CMD "$db" < "$f" 2>&1); then
                echo "ERROR (pass $pass): $f"
                echo "$out" | head -5
                $MYSQL_CMD -e "DROP DATABASE IF EXISTS \`$db\`;" || true
                return 1
            fi
        done
    done
    if [ -n "$keep" ]; then schema_of "$db" > "$keep"; fi
    $MYSQL_CMD -e "DROP DATABASE \`$db\`;"
}

# Fresh install = base/ + updates/ together; an old install only ever ran updates/. Both must end in the same schema.
check() {
    local name=$1 setup=$2 dir=$3 a b
    a=$(mktemp); b=$(mktemp)
    replay "dsim_check_$name" "$setup" "$a" "$dir/base" "$dir/updates"
    replay "dsim_check_$name" "$setup" "$b" "$dir/updates"
    if ! diff -u "$b" "$a"; then
        echo "ERROR: base/ + updates/ and updates/ alone give different $name schemas"
        rm -f "$a" "$b"
        return 1
    fi
    rm -f "$a" "$b"
    echo "OK: db-$name applies on a fresh database (base + updates, and updates alone), twice, with the same schema"
}

check characters "" "$ROOT/data/sql/db-characters"
# The world updates register chat commands, so the stock `command` table must exist.
check world "CREATE TABLE command (name VARCHAR(50) NOT NULL PRIMARY KEY, security TINYINT UNSIGNED NOT NULL DEFAULT 0, help LONGTEXT);" "$ROOT/data/sql/db-world"
