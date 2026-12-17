#!/usr/bin/env bash
# Loopback web root: probes.js, renderer.js, decode.js, full/ and reduced/.
set -euo pipefail
port=$1 out=$2 source=$3
mkdir "$out"
ab=(agent-browser --session "rooms$$")
trap '"${ab[@]}" close >/dev/null' EXIT
"${ab[@]}" open "http://127.0.0.1:$port/"
"${ab[@]}" set viewport 1280 720 2
for id in $(jq -r 'keys[] | .[0:2]' "$source"); do
    [[ $id =~ ^[0-9]{2}$ ]]
    "${ab[@]}" eval "import(location.origin+'/probes.js').then(m=>m.room('$id'))" > "$out/result.json"
    jq -er '.image' "$out/result.json" | base64 -d > "$out/$id.webp"
    jq -c 'del(.image)' "$out/result.json" | tee -a "$out/rooms.jsonl"
done
rm "$out/result.json"
jq -se --slurpfile source "$source" 'map(.id) == ($source[0]|keys|map(.[0:2]))' "$out/rooms.jsonl"
