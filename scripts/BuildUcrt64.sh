#!/usr/bin/env bash

# Build the Debug configuration from an MSYS2 UCRT64 terminal.
set -euo pipefail

if [[ "${MSYSTEM:-}" != "UCRT64" ]]; then
    echo "Please run this script from an MSYS2 UCRT64 terminal (MSYSTEM=UCRT64)." >&2
    exit 1
fi

if ! command -v cmake >/dev/null || ! command -v ninja >/dev/null; then
    echo "CMake and Ninja must be installed in the MSYS2 UCRT64 environment." >&2
    echo "Run: pacman -S --needed mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-qt6-base mingw-w64-ucrt-x86_64-python" >&2
    exit 1
fi

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$(cd -- "${script_dir}/.." && pwd)"
build_dir="${source_dir}/build/windows-ucrt64-debug"

# Ninja otherwise sizes concurrency from CPU count, which can exhaust memory
# during Debug builds. Limit AUTOMOC's internal concurrency separately.
build_jobs="${CMAKE_BUILD_PARALLEL_LEVEL:-2}"
if [[ ! "${build_jobs}" =~ ^[1-9][0-9]*$ ]]; then
    echo "CMAKE_BUILD_PARALLEL_LEVEL must be a positive integer." >&2
    exit 1
fi
echo "Build parallelism: ${build_jobs}; Qt AUTOGEN parallelism: 1"

cmake -S "${source_dir}" -B "${build_dir}" -G Ninja \
    -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_AUTOGEN_PARALLEL=1 \
    -DCMAKE_PREFIX_PATH=/ucrt64 \
    -DIEC61850_ENABLE_MODEL_READ_ONLINE:BOOL="${IEC61850_ENABLE_MODEL_READ_ONLINE:-ON}" \
    -DIEC61850_ENABLE_IED_SIM_MMS:BOOL="${IEC61850_ENABLE_IED_SIM_MMS:-OFF}"
cmake --build "${build_dir}" --parallel "${build_jobs}"

echo "Build and Qt runtime deployment completed: ${build_dir}/bin/IEC61850Simulator.exe"
