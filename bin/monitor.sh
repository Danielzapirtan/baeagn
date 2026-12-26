#! /bin/bash

for PLATFORM in pgn chess four-pass.yml; do
    gh run list --workflow $PLATFORM --status in_progress | cat
done
