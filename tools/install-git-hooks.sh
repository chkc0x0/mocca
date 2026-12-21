#!/bin/sh
set -e

root=$(git rev-parse --show-toplevel)
cd "$root"

hooks=$(git rev-parse --git-path hooks)
mkdir -p "$hooks"

for hook in tools/git-hooks/*; do
	name=$(basename "$hook")
	chmod +x "$hook"
	ln -sf "$root/$hook" "$hooks/$name"
	echo "installed $name -> $hooks/$name"
done
