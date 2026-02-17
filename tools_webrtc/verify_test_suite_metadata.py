#!/usr/bin/env python3

# Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
#
# Use of this source code is governed by a BSD-style license
# that can be found in the LICENSE file in the root of the source
# tree. An additional intellectual property rights grant can be found
# in the file PATENTS.  All contributing project authors may
# be found in the AUTHORS file in the root of the source tree.
"""
Verifies that all targets in a rtc_test_suite contribute at least one 'unittest' metadata.
This ensures that rtc_test_suite aggregates valid rtc_unittest targets or groups of them.
"""

import sys
import json
import os


def main():
    if len(sys.argv) != 3:
        print(
            "Usage: verify_test_suite_metadata.py <metadata_map_json> <output_stamp>"
        )
        return 1

    map_path = sys.argv[1]
    output_stamp = sys.argv[2]

    try:
        with open(map_path, 'r') as f:
            check_map = json.load(f)
    except Exception as e:
        print(f"Error reading input map file: {e}")
        return 1

    missing_unittests = []

    for item in check_map:
        label = item['label']
        output_file = item['output']

        # The output file contains the list of unittest labels found in the dependency tree of 'label'.
        try:
            with open(output_file, 'r') as f:
                unittests = json.load(f)
                if not unittests:
                    missing_unittests.append(label)
        except Exception as e:
            print(f"Error reading generated metadata file for {label}: {e}")
            return 1

    if missing_unittests:
        lines = [
            "Error: The following targets in rtc_test_suite do not contain any rtc_unittest dependencies:"
        ]
        for m in sorted(missing_unittests):
            lines.append(f"  {m}")
        lines.append(
            "\nEnsure these targets are groups containing rtc_unittest targets or are rtc_unittest targets themselves."
        )
        print('\n'.join(lines))
        return 1

    with open(output_stamp, 'w') as f:
        f.write("OK")

    return 0


if __name__ == '__main__':
    sys.exit(main())
