#! /bin/bash

for PLATFORM in pgn lichess-bot.yml four-pass-multiplex.yml; do
    gh run list --workflow $PLATFORM --status in_progress | cat
done
