// Assemble the same checkout that CMake used for the shaders. Reusing a site
// from an earlier run can silently compare two obsolete sets of scenes.
import { execFileSync } from 'node:child_process';
import { mkdtempSync, rmSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const [, , viewer, executable] = process.argv;
const { CITY_CHROME_HEADLESS_SHELL: chrome, CITY_GROUND_FULL: full, CITY_SPRITES: sprites } = process.env;
if (!chrome) throw Error('Set CITY_CHROME_HEADLESS_SHELL to the Chrome Headless Shell executable');
const checker = fileURLToPath(new URL('./check_city_pixels.mjs', import.meta.url));
const temp = mkdtempSync(resolve('city-check-'));
try {
 for (const variant of full ? ['full', 'reduced'] : ['reduced']) {
  const site = join(temp, variant);
  const args = [join(viewer, 'pages.mjs'), join(viewer, 'scenes'), site];
  if (sprites || variant === 'full') args.push(variant === 'full' ? full : '', sprites || '');
  // The Pages workflow normally downloads artwork. Use local files only.
  execFileSync(process.execPath, args, {stdio:'inherit', env:{...process.env, GITHUB_ACTIONS:'false'}});
  const check = page => execFileSync(process.execPath, [checker, join(site, page), executable, chrome], {stdio:'inherit'});
  if (!full || variant === 'full') check('index.html');
  check('ground/index.html');
 }
} finally {
 rmSync(temp, {recursive:true, force:true});
}
