#!/usr/bin/env vpython3
# Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
#
# Use of this source code is governed by a BSD-style license
# that can be found in the LICENSE file in the root of the source
# tree. An additional intellectual property rights grant can be found
# in the file PATENTS.  All contributing project authors may
# be found in the AUTHORS file in the root of the source tree.
"""Script to find all rtc_cc_test targets in the project using GN."""

import argparse
import json
import os
import subprocess
import sys


def find_root_path():
    root_dir = os.path.dirname(os.path.abspath(__file__))
    while os.path.basename(root_dir) not in ('src', 'chromium'):
        par_dir = os.path.normpath(os.path.join(root_dir, os.pardir))
        if par_dir == root_dir:
            raise RuntimeError('Could not find the repo root.')
        root_dir = par_dir
    return root_dir


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--build-dir', default='.')
    parser.add_argument('--output', required=True)
    parser.add_argument('--depfile', help='Optional depfile to write')
    args = parser.parse_args()

    # Use absolute path for build-dir to avoid confusion.
    build_dir = os.path.abspath(args.build_dir)

    root_dir = find_root_path()
    sys.path.append(os.path.join(root_dir, 'build'))
    import find_depot_tools
    gn_path = os.path.join(find_depot_tools.DEPOT_TOOLS_PATH, 'gn.py')

    if args.depfile:
        build_files = []
        for walk_root, _, files in os.walk(root_dir):
            if any(d in walk_root for d in ['.git', 'out', 'third_party']):
                continue
            if 'BUILD.gn' in files:
                build_files.append(
                    os.path.relpath(os.path.join(walk_root, 'BUILD.gn'),
                                    build_dir))

        with open(args.depfile, 'w', encoding='utf-8') as depfile:
            depfile.write(f"{args.output}: {' '.join(build_files)}\n")

    # Query ALL metadata for the entire graph in one single call.
    # This is significantly faster than querying each target individually.
    try:
        desc_out = subprocess.check_output(
            [
                sys.executable, gn_path, '--quiet', 'desc', '.', '*',
                'metadata', '--format=json'
            ],
            cwd=build_dir,
            stderr=subprocess.STDOUT).decode('utf-8')

        # Strip warnings before JSON (warnings start before {)
        json_start = desc_out.find('{')
        if json_start == -1:
            all_metadata = {}
        else:
            all_metadata = json.loads(desc_out[json_start:])

        all_unittests = []
        for label, data in all_metadata.items():
            # Check if this target is an rtc_cc_test.
            # The template adds a list of objects to the 'rtc_cc_test' key.
            target_metadata = data.get('metadata', {})
            if 'rtc_cc_test' in target_metadata:
                all_unittests.append({'label': label})

    except (subprocess.CalledProcessError, json.JSONDecodeError) as error:
        print(f"Error querying GN metadata: {error}")
        return 1

    with open(args.output, 'w', encoding='utf-8') as output_file:
        json.dump(all_unittests, output_file)

    return 0


if __name__ == '__main__':
    sys.exit(main())
