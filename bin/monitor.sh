#! /bin/bash

for PLATFORM in pgn chess two-pass.yml; do
    gh run list --workflow $PLATFORM --status in_progress | cat
done
