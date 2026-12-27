#!/usr/bin/env bash

cd -- "$(dirname -- "$0")/.." || exit 1

failed=0

for file in bookw.bob bookb.bob; do
    if [[ ! -r "$file" ]]; then
        printf '%s: cannot read file\n' "$file" >&2
        failed=1
        continue
    fi

    awk '
        function trim(value) {
            sub(/^[ \t\r]+/, "", value)
            sub(/[ \t\r]+$/, "", value)
            return value
        }

        function valid_move(token) {
            if (token ~ /^[0-9]+\.+/)
                sub(/^[0-9]+\.+/, "", token)
            while (token ~ /[+#?!]$/)
                sub(/[+#?!]$/, "", token)
            if (token ~ /^(O-O(-O)?|0-0(-0)?)$/)
                return 1
            return token ~ /^[KQRBN]?[a-h]?[1-8]?x?[a-h][1-8](=[NBRQ])?$/
        }

        function error(message) {
            printf "%s:%d: %s\n", FILENAME, FNR, message > "/dev/stderr"
            failed = 1
        }

        /^[ \t\r]*$/ || /^[ \t]*#/ {
            next
        }

        {
            line = $0
            delimiter_count = gsub(/\/\//, "", line)
            if (delimiter_count != 2) {
                error("expected a move path and choices separated by two // delimiters")
                next
            }

            count = split($0, sections, /\/\//)
            path = trim(sections[1])
            choices = trim(sections[2])
            if (path == "" || choices == "") {
                error("move path and choices must not be empty")
                next
            }

            path_count = split(path, moves, /[ \t\r]+/)
            for (i = 1; i <= path_count; i++) {
                if (!valid_move(moves[i])) {
                    error("invalid move notation in path: " moves[i])
                    break
                }
            }
            if (i <= path_count)
                next

            choice_count = split(choices, moves, /[ \t\r]+/)
            for (i = 1; i <= choice_count; i++) {
                choice = moves[i]
                if (choice !~ /\([0-9][0-9][0-9][0-9]\)$/) {
                    error("choice must end with a four-digit weight: " choice)
                    break
                }
                sub(/\([0-9][0-9][0-9][0-9]\)$/, "", choice)
                if (!valid_move(choice)) {
                    error("invalid move notation in choice: " moves[i])
                    break
                }
            }
        }

        END {
            exit failed
        }
    ' "$file" || failed=1
done

if (( failed )); then
    exit 1
fi

printf 'Book syntax OK: bookw.bob, bookb.bob\n'
