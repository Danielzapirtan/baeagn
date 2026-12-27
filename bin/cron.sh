#! /usr/bin/bash

while true; do
	gh workflow run lichess-bot.yml
	rm -rf cancelcron.txt
	for min in $(seq 0 59); do
		if test -f cancelcron.txt; then
			exit
		fi
	done
done

