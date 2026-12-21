"""Writes a disc manifest like make_manifest.py, from the extracted files of a disc in place of its image: path, size
and the first 8 bytes of SHA-1 of every file. No game data, only fingerprints.
Usage: make_manifest_folder.py <folder> <out.cpp> "<release, for the comment>" """
import hashlib, os, sys

def main(folder, out, release):
    files = []
    for root, _, names in os.walk(folder):
        for name in names:
            path = os.path.join(root, name)
            files.append((os.path.relpath(path, folder), path))
    # files of the folder itself first, as on the disc, then folder by folder
    files.sort(key=lambda x: (x[0].count(os.sep) > 0, x[0].lower()))
    rows, total = [], 0
    for rel, path in files:
        h = hashlib.sha1(); n = 0
        with open(path, 'rb') as f:
            while True:
                b = f.read(4 << 20)
                if not b: break
                h.update(b); n += len(b)
        rows.append('    {"%s", %uu, 0x%sull},' % (rel.replace('/', '\\').replace('\\', '\\\\'), n, h.hexdigest()[:16])); total += n
    with open(out, 'w', newline='\n') as o:
        o.write('// Written by scripts/make_manifest_folder.py from Enter the Matrix (USA) (%s), original Xbox, title 49470022.\n'
                '// Fingerprints only (path, size, first 8 bytes of SHA-1), by path: %d files, %d bytes.\n'
                '#include "app/game_setup.h"\n\nnamespace app {\n\nextern const DiscFile kDiscFiles[] = {\n' % (release, len(rows), total)
                + '\n'.join(rows) + '\n};\nextern const size_t kDiscFileCount = sizeof(kDiscFiles) / sizeof(kDiscFiles[0]);\n\n}  // namespace app\n')
    print(len(rows), 'files', total, 'bytes')
main(*sys.argv[1:])
