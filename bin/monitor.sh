#! /bin/bash

for PLATFORM in pgn four-pass.yml; do
    gh run list --workflow $PLATFORM --status in_progress | cat
done
