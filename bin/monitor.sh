#! /bin/bash

for PLATFORM in pgn chess four-pass-multiplex.yml; do
    gh run list --workflow $PLATFORM --status in_progress | cat
done
