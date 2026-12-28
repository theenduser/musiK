#!/usr/bin/env bash

flatpak-builder --user --install --force-clean build-flatpak `dirname $0`/org.musik_player.musik.yml
flatpak run org.musik_player.musik
flatpak uninstall -y org.musik_player.musik
