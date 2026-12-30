#!/usr/bin/env python3
"""Compare the state logs of two test runs made with the same seed.

The logs are written by the test binary with --state-log. A Markdown summary
is printed, and the exit code is 1 if the runs differ. With --verdict the reason
is written to that file instead, and the exit code is 0.
"""

import argparse
import collections
import sys

FIELDS = ('hash', 'draws', 'checks', 'failed checks', 'monster count',
          'monster positions')
FAILED_CHECKS = FIELDS.index('failed checks')
# These tests use the random functions of the compiler on purpose.
EXPECTED_TO_DIFFER = {'platform_rng_matches_the_standard_library'}


def load(path):
    """Return {test name: {(section, occurrence): values}} in run order."""
    tests = collections.OrderedDict()
    seen = collections.Counter()
    try:
        with open(path, encoding='utf-8', errors='replace') as log:
            lines = log.read().split('\n')
    except FileNotFoundError:
        return tests
    for line in lines:
        parts = line.split('\t')
        if len(parts) != 2 + len(FIELDS):
            continue
        name, section = parts[0], parts[1]
        key = (section, seen[name, section])
        seen[name, section] += 1
        tests.setdefault(name, collections.OrderedDict())[key] = parts[2:]
    return tests


def differences(first, second):
    """Return what differs between the two results of one test."""
    if first is None or second is None:
        return ['ran on one system only']
    if first.keys() != second.keys():
        return ['sections']
    found = set()
    for key, values in first.items():
        for field, a, b in zip(FIELDS, values, second[key]):
            if a != b:
                found.add(field)
    return [field for field in FIELDS if field in found]


def failed_tests(tests):
    return sum(
        any(values[FAILED_CHECKS] != '0' for values in sections.values())
        for sections in tests.values())


def fail(verdict_path, message):
    """Report why the comparison failed and return the exit code."""
    if not verdict_path:
        return 1
    with open(verdict_path, 'w', encoding='utf-8') as verdict:
        verdict.write(message)
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('windows_log')
    parser.add_argument('linux_log')
    parser.add_argument('--seed', required=True)
    parser.add_argument('--verdict')
    args = parser.parse_args()

    windows = load(args.windows_log)
    linux = load(args.linux_log)

    print('## Windows and Linux comparison')
    print()
    print('Seed: `{}`'.format(args.seed))
    print()

    missing = [system for system, tests in
               (('Windows', windows), ('Linux', linux)) if not tests]
    if missing:
        print('**No results from: {}.** Check the log of that job.'
              .format(', '.join(missing)))
        return fail(args.verdict,
                    'No results from {}, so nothing was compared.'
                    .format(' and '.join(missing)))

    names = list(linux) + [name for name in windows if name not in linux]
    compared = [name for name in names if name not in EXPECTED_TO_DIFFER]
    mismatched = []
    for name in compared:
        found = differences(windows.get(name), linux.get(name))
        if found:
            mismatched.append((name, ', '.join(found)))

    print('| | |')
    print('|---|---|')
    print('| Tests compared | {} |'.format(len(compared)))
    print('| **Mismatched** | **{}** |'.format(len(mismatched)))
    if mismatched:
        name, found = mismatched[0]
        print('| **First mismatch** | `{}` ({}) |'.format(
            name.replace('|', '\\|'), found))
    print('| Failed tests on Windows | {} |'.format(failed_tests(windows)))
    print('| Failed tests on Linux | {} |'.format(failed_tests(linux)))
    skipped = len(names) - len(compared)
    if skipped:
        print('| Skipped, expected to differ | {} |'.format(skipped))

    if not mismatched:
        return 0

    print()
    print('<details><summary>All mismatched tests</summary>')
    print()
    for name, found in mismatched:
        print('- `{}`: {}'.format(name, found))
    print()
    print('</details>')
    return fail(args.verdict,
                '{} of {} tests differ between Windows and Linux. First: {}. '
                'See the summary for the full list.'
                .format(len(mismatched), len(compared), mismatched[0][0]))


if __name__ == '__main__':
    sys.exit(main())
