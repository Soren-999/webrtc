#!/usr/bin/env python3

# Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
#
# Use of this source code is governed by a BSD-style license
# that can be found in the LICENSE file in the root of the source
# tree. An additional intellectual property rights grant can be found
# in the file PATENTS.  All contributing project authors may
# be found in the AUTHORS file in the root of the source tree.
"""
This checks that the unittest is included in some rtc_test_suite.
"""

import argparse
import json
import os
import sys


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('suite_members_json')
    parser.add_argument('target_label')
    parser.add_argument('stamp_file')
    args = parser.parse_args()

    try:
        with open(args.suite_members_json, 'r') as file:
            suite_members = set(json.load(file))
    except (IOError, json.JSONDecodeError) as err:
        print(f"Error reading unittests from {args.suite_members_json}: {err}")
        return 1

    if args.target_label not in suite_members:
        print(f"""
        Error: Test {args.target_label} is not included in any rtc_test_suite.
        Please add {args.target_label} to a test suite so it may be run on CQ.
        The tests suits are listed in the :test_suites gn group.
        All tests: {suite_members}
            """)
        return 1

    with open(args.stamp_file, 'w') as file:
        os.utime(args.stamp_file, None)

    return 0


if __name__ == '__main__':
    sys.exit(main())
