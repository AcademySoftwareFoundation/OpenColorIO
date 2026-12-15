#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright Contributors to the OpenColorIO Project.

set -ex

DOXYGEN_LOCATION="$1"

# Download and extract the latest Doxygen using PowerShell (avoids reliance on
# chocolatey, jq, or unzip, which are flaky/unavailable on the runners).
HERE=$(dirname "$0")
powershell -NoProfile -ExecutionPolicy Bypass -File "$HERE/install_doxygen.ps1" -DoxygenLocation "$DOXYGEN_LOCATION"
