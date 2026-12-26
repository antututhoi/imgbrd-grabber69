#!/usr/bin/env bash
# Copy all relevant files into a given directory
# Usage: ./scripts/package.sh "target_directory"

# Create the application directory
APP_DIR="$1"
mkdir -p "$APP_DIR"

# Copy built files
cp build/gui/Grabber* "$APP_DIR" 2> /dev/null
cp build/cli/Grabber-cli* "$APP_DIR" 2> /dev/null
cp build/languages/*.qm "$APP_DIR/languages/" 2> /dev/null

# Copy other required files to the release directory
if type rsync &> /dev/null; then
    rsync -ar --exclude-from="src/sites/exclude.txt" src/sites "$APP_DIR"
else
    echo "rsync not found, could not copy sites"
fi
cp -r src/dist/common/* "$APP_DIR"
echo "This file makes the program keep its settings in this folder." > "$APP_DIR/portable.txt"
