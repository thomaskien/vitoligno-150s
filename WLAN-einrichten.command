#!/bin/bash
set -eu
umask 077

cd "$(dirname "$0")"
venv_python="$HOME/.venvs/vitoligno/bin/python"
config_dir="$HOME/.config/vitoligno"
if [ ! -x "$venv_python" ]; then
    export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
    python3.12 -m venv "$HOME/.venvs/vitoligno"
fi
if ! "$venv_python" -c 'import esp_idf_nvs_partition_gen' 2>/dev/null; then
    "$venv_python" -m pip install --disable-pip-version-check 'esp-idf-nvs-partition-gen==0.4.0'
fi
mkdir -p "$config_dir"
echo "Vitoligno 150-S · Netzwerkzugang"
echo "Passwörter bleiben bei der Eingabe unsichtbar."
exec "$venv_python" tools/netzkonfig.py --bearbeiten "$config_dir/netz.bin"
