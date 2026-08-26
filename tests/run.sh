#!/usr/bin/env bash
#
# Runs everything about this module that can be checked without Windows and
# without an Audacity build. CI against real Audacity remains authoritative;
# this is the fast local loop.
#
#   1. protocol_test  - the JSON wire format, pure and portable
#   2. server_test    - TcpServer framing/threading, via a POSIX shim for Winsock
#   3. syntax check   - the three Audacity-coupled files, via stub headers
#
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(dirname "$here")"
module="$root/mod-remote-control"
deps="$here/.deps"
build="$here/.build"

audacity_tag="Audacity-3.7.8"
rapidjson_version="1.1.0"

mkdir -p "$deps" "$build"

# --- dependencies (not vendored: rapidjson is MIT, ModuleConstants.h is GPL) --

if [[ ! -d "$deps/rapidjson-$rapidjson_version" ]]; then
    echo "==> fetching rapidjson $rapidjson_version"
    curl -sL "https://github.com/Tencent/rapidjson/archive/refs/tags/v$rapidjson_version.tar.gz" \
        | tar xz -C "$deps"
fi
rapidjson_include="$deps/rapidjson-$rapidjson_version/include"

if [[ ! -f "$deps/stubs/ModuleConstants.h" ]]; then
    echo "==> fetching ModuleConstants.h from $audacity_tag"
    mkdir -p "$deps/stubs"
    curl -sf -o "$deps/stubs/ModuleConstants.h" \
        "https://raw.githubusercontent.com/audacity/audacity/$audacity_tag/libraries/lib-utility/ModuleConstants.h"
    # UTILITY_API is the one thing that header needs from the rest of Audacity.
    sed -i '1i #define UTILITY_API' "$deps/stubs/ModuleConstants.h"
fi

warn=(-Wall -Wextra)
includes=(-I"$module" -isystem "$rapidjson_include")

# --- 1. protocol -------------------------------------------------------------

echo
echo "==> protocol_test"
g++ -std=c++17 "${warn[@]}" "${includes[@]}" \
    "$module/Protocol.cpp" "$here/protocol_test.cpp" \
    -o "$build/protocol_test"
"$build/protocol_test"

# --- 2. socket layer ---------------------------------------------------------

echo
echo "==> server_test (ThreadSanitizer)"
g++ -std=c++17 "${warn[@]}" -pthread -fsanitize=thread -g \
    -I"$here/winshim" "${includes[@]}" \
    "$module/TcpServer.cpp" "$module/Protocol.cpp" "$here/server_test.cpp" \
    -o "$build/server_test"

# TSan needs ASLR off on some kernels ("unexpected memory mapping").
if ! "$build/server_test"; then
    echo "    retrying with ASLR disabled"
    setarch "$(uname -m)" -R "$build/server_test"
fi

# --- 3. the Audacity-coupled files -------------------------------------------

echo
echo "==> syntax check against stub headers"
for file in TransportState CommandHandler ModuleMain; do
    printf '    %-22s' "$file.cpp"
    g++ -std=c++17 -fsyntax-only "${warn[@]}" \
        -DAUDACITY_VERSION_STRING='L"3.7.8"' \
        -I"$here/stubs" -I"$deps/stubs" -I"$here/winshim" "${includes[@]}" \
        "$module/$file.cpp"
    echo 'ok'
done

echo
echo "all checks passed"
