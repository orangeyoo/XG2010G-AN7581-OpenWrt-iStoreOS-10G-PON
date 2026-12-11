#!/usr/bin/env python3
"""Export a history-free public snapshot of this tree (open-source release).

The output is a fresh git repository holding exactly the files tracked at
HEAD on the chosen branch, minus INTERNAL paths, plus the submodule
gitlinks. History is never copied. The export refuses to run on a dirty
tree and fails when a private key, a machine-specific path or a build host
name would be published.

    python3 -I project/scripts/export_public.py --out ../xg2010g-public

Nothing is pushed; publishing is a separate, explicit step.
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]

# Engineering notes and agent instructions that stay private.
INTERNAL = (
    'AGENTS.md',
    '.vscode',
    'project/docs/CURRENT-STATUS.md',
    'project/docs/access-support.md',
    'project/docs/board-support.md',
    'project/docs/hw-bringup-checklist.md',
    'project/provenance/quarantine',
)

# (label, pattern): none may appear in a published text file.
FORBIDDEN = (
    ('private key block', r'-----BEGIN [A-Z ]*PRIVATE KEY-----'),
    ('local checkout path', r'(?<![A-Za-z0-9_.-])/work/'),
    ('windows user profile', r'[A-Za-z]:\\Users\\|/mnt/[a-z]/Users/'),
    ('build host distro', r'XR1710G-Build'),
    ('build host name', r'DESKTOP-[A-Z0-9]+|BF-2026[0-9]+'),
)

# The scanner and its own test carry the forbidden patterns as fixtures.
SCAN_SKIP = ('project/scripts/export_public.py',
             'project/tests/test_export_public.py')


def git(*args, cwd=ROOT):
    result = subprocess.run(['git', *args], cwd=cwd, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if result.returncode:
        raise RuntimeError('git %s failed: %s' % (
            ' '.join(args[:2]), result.stderr.strip()))
    return result.stdout


def is_internal(path):
    return any(path == item or path.startswith(item + '/') for item in INTERNAL)


def entries():
    """[(mode, sha, path)] for every blob and gitlink at HEAD."""
    rows = []
    for line in git('ls-tree', '-r', '-z', 'HEAD').split('\0'):
        if line:
            meta, path = line.split('\t', 1)
            mode, kind, sha = meta.split()
            rows.append((mode, sha, path))
    return rows


def scan(repo):
    """Fail on the first forbidden pattern so the fix is obvious."""
    for label, pattern in FORBIDDEN:
        hits = subprocess.run(
            ['git', 'grep', '--cached', '-I', '-l', '-P', '-e', pattern, '--', '.',
             *[':(exclude)' + skip for skip in SCAN_SKIP]],
            cwd=repo, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if hits.returncode == 0:
            shown = ' '.join(hits.stdout.split()[:10])
            raise SystemExit('export_public: %s would be published: %s' % (label, shown))
        if hits.returncode != 1:
            raise RuntimeError('git grep failed: ' + hits.stderr.strip())


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--out', required=True, type=Path,
                        help='new repository directory (must not exist)')
    parser.add_argument('--branch', default='source-1.0')
    parser.add_argument('--author-name', default='Orangeyoo')
    parser.add_argument('--author-email',
                        default='46080419+orangeyoo@users.noreply.github.com')
    parser.add_argument('--message',
                        default='Wiro iStore for the Gemtek XG2010G: source snapshot')
    args = parser.parse_args()

    if git('status', '--porcelain=v1').strip():
        raise SystemExit('export_public: commit all source inputs before exporting')
    head = git('rev-parse', 'HEAD').strip()
    branch = git('rev-parse', '--abbrev-ref', 'HEAD').strip()
    rows = [row for row in entries() if not is_internal(row[2])]
    out = args.out.resolve()
    if out.exists():
        raise SystemExit('export_public: output directory already exists: ' + str(out))
    out.mkdir(parents=True)

    # Writes exactly the tracked files, unaffected by export attributes.
    git('checkout-index', '-a', '--prefix=' + str(out) + '/')
    for item in INTERNAL:
        target = out / item
        if target.is_dir():
            shutil.rmtree(target)
        elif target.exists():
            target.unlink()

    git('init', '-q', '-b', args.branch, cwd=out)
    # Ignore rules must not drop a file that is tracked in the source tree.
    git('add', '-A', '-f', cwd=out)
    for mode, sha, path in rows:
        if mode == '160000':
            # An empty directory, as in a clone before submodule init.
            (out / path).mkdir(parents=True, exist_ok=True)
            git('update-index', '--add', '--cacheinfo', '%s,%s,%s' % (mode, sha, path), cwd=out)

    exported = sorted(filter(None, git('ls-files', '-s', '-z', cwd=out).split('\0')))
    expected = sorted('%s %s 0\t%s' % (mode, sha, path) for mode, sha, path in rows)
    if exported != expected:
        raise SystemExit('export_public: snapshot differs from HEAD\n'
                         'missing: %s\nextra: %s' % (
                             sorted(set(expected) - set(exported))[:5],
                             sorted(set(exported) - set(expected))[:5]))
    scan(out)

    env = dict(os.environ, GIT_AUTHOR_NAME=args.author_name,
               GIT_AUTHOR_EMAIL=args.author_email,
               GIT_COMMITTER_NAME=args.author_name,
               GIT_COMMITTER_EMAIL=args.author_email)
    body = ('%s\n\nHistory-free snapshot of %s (%s). Firmware Wiro iStore 1.2 '
            'binaries were built from this source tree.' % (args.message, head, branch))
    result = subprocess.run(['git', 'commit', '-q', '-m', body], cwd=out, env=env,
                            text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if result.returncode:
        raise RuntimeError('git commit failed: ' + result.stderr.strip())
    size = sum(int(git('cat-file', '-s', sha, cwd=out).strip())
               for mode, sha, path in rows if mode != '160000')
    print('Exported %d files (%.1f MB) and %d submodule links to %s on %s, commit %s'
          % (sum(1 for row in rows if row[0] != '160000'), size / 1048576,
             sum(1 for row in rows if row[0] == '160000'), out, args.branch,
             git('rev-parse', '--short', 'HEAD', cwd=out).strip()))


if __name__ == '__main__':
    try:
        main()
    except RuntimeError as exc:
        print(exc, file=sys.stderr)
        sys.exit(1)
