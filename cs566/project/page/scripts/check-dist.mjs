import { createHash } from 'node:crypto'
import { readFileSync, readdirSync } from 'node:fs'
import { strict as assert } from 'node:assert'

const read = path => readFileSync(new URL('../dist/' + path, import.meta.url))
const html = read('index.html').toString()
assert.match(html, /src="\/assets\/[^"]+\.js"/)
for (const [, file] of html.matchAll(/(?:href|src)="\/([^"]+)"/g)) {
  assert(read(file).length > 0, file)
}
for (const file of readdirSync(new URL('../dist/assets/', import.meta.url))) {
  if (!file.endsWith('.js')) continue
  assert.doesNotMatch(read('assets/' + file).toString(), /github\.com\/Donkey0322\/GrassVIO|donkey0322\.github\.io\/GrassVIO/i)
}

const manifest = JSON.parse(read('data/sources.json').toString())
for (const { publicPath, sha256 } of manifest.files) {
  assert.equal(createHash('sha256').update(read(publicPath)).digest('hex'), sha256, publicPath)
}
for (const file of Object.keys(manifest.videos)) {
  assert.equal(read(file).toString('ascii', 4, 8), 'ftyp', file)
}
assert.match(read('media/structure-world-20261119.ply').toString('ascii', 0, 4), /^ply/)
console.log('Verified site paths, research checksums, MP4 headers and the point cloud.')
