#! /bin/bash

for PLATFORM in pgn chess; do
    gh run list --workflow $PLATFORM --status in_progress | cat
done
