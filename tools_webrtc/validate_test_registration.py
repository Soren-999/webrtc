#!/usr/bin/env vpython3
# Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
#
# Use of this source code is governed by a BSD-style license
# that can be found in the LICENSE file in the root of the source
# tree. An additional intellectual property rights grant can be found
# in the file PATENTS.  All contributing project authors may
# be found in the AUTHORS file in the root of the source tree.
"""Script to validate test registration using GN metadata files."""

import argparse
import json
import sys


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--all-tests', required=True)
    parser.add_argument('--suite-tests', required=True)
    parser.add_argument('--stamp', required=True)
    args = parser.parse_args()

    try:
        with open(args.all_tests, 'r', encoding='utf-8') as all_tests_file:
            all_tests_metadata = json.load(all_tests_file)
        with open(args.suite_tests, 'r', encoding='utf-8') as suite_tests_file:
            suite_tests_metadata = json.load(suite_tests_file)
    except (IOError, json.JSONDecodeError) as error:
        print(f"Error reading metadata files: {error}")
        return 1

    all_tests = {
        item['label']
        for item in all_tests_metadata if 'label' in item
    }
    suite_tests = {
        item['label']
        for item in suite_tests_metadata if 'label' in item
    }

    orphans = all_tests - suite_tests

    if orphans:
        print("\nERROR: The following rtc_unittest targets are reachable from "
              "the root build but NOT registered in any rtc_test_suite:")
        for orphan in sorted(list(orphans)):
            print(f"  {orphan}")
        print(
            "\nThey will not run on CQ! Please add them to an rtc_test_suite "
            "in the root BUILD.gn or a relevant sub-directory.\n")
        return 1

    # Create stamp file on success
    with open(args.stamp, 'w', encoding='utf-8') as stamp_file:
        stamp_file.write('success')

    return 0


if __name__ == '__main__':
    sys.exit(main())
