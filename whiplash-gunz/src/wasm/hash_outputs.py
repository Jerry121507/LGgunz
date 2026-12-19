#!/usr/bin/env python3
"""
hash_outputs.py -- Post-build content hashing for cache busting.

Renames output files with content hashes (SHA256, 8 hex chars) and patches
all cross-file references to use the new hashed filenames.

Processing order (bottom-up, leaves first):
  1. Hash GunzWasm.wasm and MatchServer.wasm (leaf files, no references to patch)
  2. Patch MatchServer.js  (references MatchServer.wasm), then hash it
  3. Patch MatchServerWorker.js (references MatchServer.js), then hash it
  4. Patch GunzWasm.js (references GunzWasm.wasm and MatchServerWorker.js), then hash it
  5. Hash GunzWasm post-js bundle (no internal references)
  6. Hash CSS assets referenced by GunzWasm.html
  7. Patch GunzWasm.html (references GunzWasm.js and CSS assets) -- NOT hashed (entry point)

Usage:
  python3 hash_outputs.py --build-dir /workspace/build
"""

import argparse
import glob
import hashlib
import json
import os
import sys


def sha256_file(filepath):
    """Compute SHA256 of a file, return first 8 hex chars."""
    h = hashlib.sha256()
    with open(filepath, 'rb') as f:
        for chunk in iter(lambda: f.read(65536), b''):
            h.update(chunk)
    return h.hexdigest()[:8]


def hashed_name(original, hash_hex):
    """Insert hash before extension: 'Foo.js' -> 'Foo-a1b2c3d4.js'"""
    base, ext = os.path.splitext(original)
    return '{}-{}{}'.format(base, hash_hex, ext)


def patch_file(filepath, replacements):
    """Read file, apply all (old, new) string replacements, write back.

    Each replacement is verified to have at least one occurrence.
    Raises ValueError if a pattern is not found.
    """
    with open(filepath, 'rb') as f:
        content = f.read()

    for old_str, new_str in replacements:
        old_bytes = old_str.encode('utf-8')
        new_bytes = new_str.encode('utf-8')
        count = content.count(old_bytes)
        if count == 0:
            raise ValueError(
                'Pattern {!r} not found in {}'.format(old_str, filepath)
            )
        content = content.replace(old_bytes, new_bytes)
        print('  [{}] {!r} -> {!r} ({} occurrence(s))'.format(
            os.path.basename(filepath), old_str, new_str, count))

    with open(filepath, 'wb') as f:
        f.write(content)


def rename_file(build_dir, old_name, new_name):
    """Rename file in build_dir. Returns new full path."""
    old_path = os.path.join(build_dir, old_name)
    new_path = os.path.join(build_dir, new_name)
    os.rename(old_path, new_path)
    print('  Renamed: {} -> {}'.format(old_name, new_name))
    return new_path


def discover_css_inputs(build_dir):
    """Return sorted CSS inputs under build_dir/js/ as relative paths."""
    pattern = os.path.join(build_dir, 'js', '**', '*.css')
    css_paths = sorted(glob.glob(pattern, recursive=True))
    return [os.path.relpath(path, build_dir) for path in css_paths]


def hash_and_rename(build_dir, filename):
    """Hash a file and rename it. Returns (new_filename, hash_hex)."""
    filepath = os.path.join(build_dir, filename)
    if not os.path.isfile(filepath):
        raise FileNotFoundError('Expected file not found: {}'.format(filepath))

    hash_hex = sha256_file(filepath)
    new_name = hashed_name(filename, hash_hex)
    rename_file(build_dir, filename, new_name)
    return new_name, hash_hex


def main():
    parser = argparse.ArgumentParser(
        description='Add content hashes to GunzWasm build outputs.',
    )
    parser.add_argument('--build-dir', required=True,
                        help='Path to build output directory')
    args = parser.parse_args()

    build_dir = args.build_dir
    manifest = {}

    # In-browser (worker mode) MatchServer assets are optional. They only exist
    # when the WASM MatchServer has been built and copied in. On branches that do
    # not carry the WASM MatchServer implementation, worker mode is sealed off and
    # these files are absent -- the client build must still succeed. Presence of
    # MatchServer.wasm is the single gate for the whole worker asset chain.
    worker_present = os.path.isfile(os.path.join(build_dir, 'MatchServer.wasm'))

    # Verify all expected files exist before starting
    expected_files = ['GunzWasm.html', 'GunzWasm.js', 'GunzWasm.wasm']
    if worker_present:
        expected_files += ['MatchServer.js', 'MatchServerWorker.js']
    missing = []
    for fname in expected_files:
        fpath = os.path.join(build_dir, fname)
        if not os.path.isfile(fpath):
            missing.append(fpath)
    if missing:
        for fpath in missing:
            print('ERROR: Missing expected file: {}'.format(fpath),
                  file=sys.stderr)
        sys.exit(1)

    print('[hash_outputs] Starting content hashing...')
    if not worker_present:
        print('[hash_outputs] MatchServer.wasm not found -- skipping worker '
              'mode assets (worker mode sealed).')

    # -- Step 1: Hash leaf .wasm files (no internal references to patch) --
    print('\nStep 1: Hashing .wasm files...')

    gunzwasm_wasm_new, _ = hash_and_rename(build_dir, 'GunzWasm.wasm')
    manifest['GunzWasm.wasm'] = gunzwasm_wasm_new

    matchserverworker_js_new = None
    if worker_present:
        matchserver_wasm_new, _ = hash_and_rename(build_dir, 'MatchServer.wasm')
        manifest['MatchServer.wasm'] = matchserver_wasm_new

        # -- Step 2: Patch MatchServer.js (references MatchServer.wasm), then hash --
        print('\nStep 2: Patching and hashing MatchServer.js...')
        patch_file(
            os.path.join(build_dir, 'MatchServer.js'),
            [('MatchServer.wasm', matchserver_wasm_new)],
        )
        matchserver_js_new, _ = hash_and_rename(build_dir, 'MatchServer.js')
        manifest['MatchServer.js'] = matchserver_js_new

        # -- Step 3: Patch MatchServerWorker.js (references MatchServer.js), then hash --
        print('\nStep 3: Patching and hashing MatchServerWorker.js...')
        patch_file(
            os.path.join(build_dir, 'MatchServerWorker.js'),
            [('MatchServer.js', matchserver_js_new)],
        )
        matchserverworker_js_new, _ = hash_and_rename(
            build_dir, 'MatchServerWorker.js')
        manifest['MatchServerWorker.js'] = matchserverworker_js_new
    else:
        print('\nSteps 2-3: Skipped (worker mode sealed).')

    # -- Step 4: Patch GunzWasm.js (refs GunzWasm.wasm + MatchServerWorker.js), then hash --
    print('\nStep 4: Patching and hashing GunzWasm.js...')
    gunzwasm_js_replacements = [('GunzWasm.wasm', gunzwasm_wasm_new)]
    if matchserverworker_js_new is not None:
        gunzwasm_js_replacements.append(
            ('MatchServerWorker.js', matchserverworker_js_new))
    patch_file(
        os.path.join(build_dir, 'GunzWasm.js'),
        gunzwasm_js_replacements,
    )
    gunzwasm_js_new, _ = hash_and_rename(build_dir, 'GunzWasm.js')
    manifest['GunzWasm.js'] = gunzwasm_js_new

    # -- Step 5: Hash GunzWasm post-js bundle (no internal references) --
    print('\nStep 5: Hashing GunzWasm post-js bundle...')
    gunz_post_new, _ = hash_and_rename(build_dir, 'gunz_post.js')
    manifest['gunz_post.js'] = gunz_post_new

    # -- Step 6: Hash CSS assets individually --
    # The shell links feature CSS files directly, so producing an unreferenced
    # style.css bundle would neither load styles nor permit cache busting.
    print('\nStep 6: Hashing CSS assets...')
    css_inputs = discover_css_inputs(build_dir)
    if not css_inputs:
        raise FileNotFoundError('No CSS assets found under {}'.format(
            os.path.join(build_dir, 'js')))

    css_replacements = []
    for css_input in css_inputs:
        css_new, _ = hash_and_rename(build_dir, css_input)
        manifest[css_input] = css_new
        css_replacements.append((css_input, css_new))

    # -- Step 7: Patch GunzWasm.html (references JS + CSS assets) -- NOT hashed --
    print('\nStep 7: Patching GunzWasm.html...')
    patch_file(
        os.path.join(build_dir, 'GunzWasm.html'),
        [('GunzWasm.js', gunzwasm_js_new)] + css_replacements,
    )

    # -- Write manifest --
    manifest_path = os.path.join(build_dir, 'hash_manifest.json')
    with open(manifest_path, 'w') as f:
        json.dump(manifest, f, indent=2)
    print('\n[hash_outputs] Manifest written to {}'.format(manifest_path))
    print('[hash_outputs] Done. {} files hashed.'.format(len(manifest)))


if __name__ == '__main__':
    main()
