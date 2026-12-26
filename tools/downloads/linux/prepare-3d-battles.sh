#!/bin/sh
# Once, before the first 3D battle. Needs your disc image: prepare-3d-battles.sh path/to/cd.iso
cd "$(dirname "$0")" && exec prepare-battles/python/bin/python3 prepare-battles/prepare_battles.py "$@"
