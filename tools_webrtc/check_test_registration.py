#!/usr/bin/env vpython3
# Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
#
# Use of this source code is governed by a BSD-style license
# that can be found in the LICENSE file in the root of the source
# tree. An additional intellectual property rights grant can be found
# in the file PATENTS.  All contributing project authors may
# be found in the AUTHORS file in the root of the source tree.
"""Script to verify that all rtc_unittest targets are registered in a suite.

This script uses static analysis (regex) to find all rtc_unittest definitions
and ensure they are listed in at least one rtc_test_suite.
"""

import os
import re
import sys


def resolve_label(label, current_dir):
    """Resolves a GN label to an absolute path-based label."""
    if label.startswith('//'):
        return label
    if label.startswith(':'):
        return f"//{current_dir}{label}"
    if ':' in label:
        # relative path like "p2p:test" or "../api:test"
        path, target = label.split(':', 1)
        abs_path = os.path.normpath(os.path.join(current_dir, path))
        return f"//{abs_path}:{target}"
    # just target name in current dir
    return f"//{current_dir}:{label}"


def main():
    # Regular expressions for finding tests and suites.
    unittest_re = re.compile(r'rtc_unittest\("([^"]+)"\)')
    # Find rtc_test_suite blocks and capture their contents.
    suite_block_re = re.compile(r'rtc_test_suite\("([^"]+)"\)\s*\{([^\}]*)\}',
                                re.DOTALL)
    # Find 'tests = [...]' or 'tests += [...]' within a suite block.
    tests_attr_re = re.compile(r'tests\s*(\+?=)\s*\[([^\]]*)\]', re.DOTALL)
    label_re = re.compile(r'"([^"]+)"')

    all_unittests = set()
    registered_tests = set()

    for root, _, files in os.walk('.'):
        # Skip directories that don't contain WebRTC GN files.
        if any(d in root for d in ['.git', 'out', 'third_party']):
            continue

        for filename in files:
            if filename == 'BUILD.gn' or filename.endswith('.gni'):
                file_path = os.path.join(root, filename)
                rel_dir = os.path.relpath(root, '.').replace(os.path.sep, '/')
                if rel_dir == '.':
                    rel_dir = ''

                try:
                    with open(file_path, 'r', encoding='utf-8') as gn_file:
                        content = gn_file.read()

                        # 1. Find all defined unittests.
                        for match in unittest_re.finditer(content):
                            all_unittests.add(
                                resolve_label(match.group(1), rel_dir))

                        # 2. Find all registered tests within suites.
                        for suite_match in suite_block_re.finditer(content):
                            suite_body = suite_match.group(2)
                            for tests_match in tests_attr_re.finditer(
                                    suite_body):
                                tests_content = tests_match.group(2)
                                for label_match in label_re.finditer(
                                        tests_content):
                                    registered_tests.add(
                                        resolve_label(label_match.group(1),
                                                      rel_dir))
                except IOError as error:
                    print(f"Warning: Could not read {file_path}: {error}")
                    continue

    orphans = all_unittests - registered_tests

    if orphans:
        print(
            "\nERROR: The following rtc_unittest targets are defined but NOT "
            "registered in any rtc_test_suite:")
        for orphan in sorted(list(orphans)):
            print(f"  {orphan}")
        print(
            "\nThey will not run on CQ! Please add them to an rtc_test_suite "
            "in the root BUILD.gn or a relevant sub-directory.\n")
        return 1

    print("All rtc_unittest targets are correctly registered.")
    return 0


if __name__ == '__main__':
    sys.exit(main())
