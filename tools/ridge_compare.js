// Build ridge_compare.c alongside model.c and render.c with -DHOST -lm.
// Run: node tools/ridge_compare.js rolling /path/to/compiled/ridge_compare 0 > comparison.ppm
const data = require('../src/pkjs/data');
const path = require('path');
const {execFileSync} = require('child_process');
const name = process.argv[2] || 'rolling';
if (!['rolling', 'valley', 'flat'].includes(name)) throw Error('Unknown fixture');
const fixture = require(path.join(__dirname, '../tests/terrain', name + '.json'));
const center = fixture.grid.elevation[45];
const classic = data.sky(fixture.base, center);
const layered = data.layeredSky(fixture.base, fixture.extra, center);
process.stdout.write(execFileSync(process.argv[3], [process.argv[4] || '0'], {
  input: classic.concat(layered).join(' '), maxBuffer: 4*1024*1024
}));
