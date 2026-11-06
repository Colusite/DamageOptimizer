// Compiles the C++ engine to WebAssembly and puts it in engine/built/.
//
//   node tools/build-engine.mjs          builds the engine
//   node tools/build-engine.mjs test     builds and runs its tests, add words to run only the tests with them in the name
//
// Needs Emscripten. It is looked for in the folder EMSDK names, then in `emsdk` in your user folder, then on the PATH.
// Compiled parts are kept in engine/build/, so only files that changed are compiled again.
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
const ENGINE = path.join(ROOT, 'engine');
const BUILD = path.join(ENGINE, 'build');

// ─── Emscripten ──────────────────────────────────────────────────────────────

const SDK = [process.env.EMSDK, path.join(os.homedir(), 'emsdk')].find((folder) => folder && fs.existsSync(path.join(folder, 'upstream')));
const EMSCRIPTEN = SDK && path.join(SDK, 'upstream', 'emscripten');

// Emscripten needs Python, and brings its own on Windows
if (SDK && process.platform === 'win32' && !process.env.EMSDK_PYTHON) {
    const pythons = path.join(SDK, 'python');
    const python = fs.readdirSync(pythons).map((folder) => path.join(pythons, folder, 'python.exe')).find((file) => fs.existsSync(file));
    if (python) process.env.EMSDK_PYTHON = python;
}

const SHARED = ['-O3', '-flto', '-fwasm-exceptions', '-sWASM_LEGACY_EXCEPTIONS=1'];
const COMPILE = [
    ...SHARED, '-std=c++23', '-Wall', '-Wextra', '-Wshadow', '-Werror', '-Wno-missing-braces',
    '-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST', // stops at an index outside of a list instead of reading on
];
const LINK = [...SHARED, '-sALLOW_MEMORY_GROWTH', '-sSTACK_SIZE=1MB'];
const LINK_ENGINE = [...LINK, '-lembind', '-sMODULARIZE', '-sEXPORT_ES6', '-sENVIRONMENT=node,worker', '-sINCOMING_MODULE_JS_API=wasmBinary'];
const LINK_TESTS = [...LINK, '-sNODERAWFS', '-sEXIT_RUNTIME'];

function run(program, args, folder = ENGINE) {
    return new Promise((resolve) => {
        const child = spawn(program, args, { cwd: folder, stdio: 'inherit' });
        child.on('error', (e) => { console.error(`${program} did not work. ${e.message}`); resolve(false); });
        child.on('exit', (code) => resolve(code === 0));
    });
}

const em = (args) => run(EMSCRIPTEN ? path.join(EMSCRIPTEN, process.platform === 'win32' ? 'em++.exe' : 'em++') : 'em++', args);

// ─── Compiling ───────────────────────────────────────────────────────────────

const AT_ONCE = Math.max(1, Math.min(8, os.availableParallelism() - 2));
const files = (folder, ending) => fs.readdirSync(path.join(ENGINE, folder)).filter((name) => name.endsWith(ending)).map((name) => `${folder}/${name}`);
const changedAt = (file) => fs.statSync(file, { throwIfNoEntry: false })?.mtimeMs ?? 0;

// Makes one .o file per .cpp file. A changed header compiles everything again.
async function compile(sources) {
    fs.mkdirSync(BUILD, { recursive: true });
    const headers = [...files('src', '.hpp'), ...files('tests', '.hpp')].map((file) => path.join(ENGINE, file));
    const newest = Math.max(...[...headers, fileURLToPath(import.meta.url)].map(changedAt));
    const parts = sources.map((source) => ({ source, object: `build/${source.replace('/', '-')}.o` }));
    const waiting = parts.filter(({ source, object }) => changedAt(path.join(ENGINE, object)) < Math.max(newest, changedAt(path.join(ENGINE, source))));
    let isFine = true;
    const work = async () => { for (let part = waiting.shift(); part; part = waiting.shift()) isFine = await em([...COMPILE, '-c', part.source, '-o', part.object]) && isFine; };
    await Promise.all(Array.from({ length: AT_ONCE }, work));
    if (!isFine) process.exit(1);
    return parts.map(({ object }) => object);
}

async function link(sources, args) {
    if (!await em([...await compile(sources), ...args])) process.exit(1);
}

// ─── The engine ──────────────────────────────────────────────────────────────

// What Emscripten puts into the built engine asks for its licence to come along
function writeLicences() {
    const parts = [
        ['Emscripten', 'LICENSE'], ['musl', 'system/lib/libc/musl/COPYRIGHT'], ['libc++', 'system/lib/libcxx/LICENSE.TXT'],
        ['libc++abi', 'system/lib/libcxxabi/LICENSE.TXT'], ['libunwind', 'system/lib/libunwind/LICENSE.TXT'], ['compiler-rt', 'system/lib/compiler-rt/LICENSE.TXT'],
    ].map(([name, file]) => `${name}\n\n${fs.readFileSync(path.join(EMSCRIPTEN, file), 'utf8').replaceAll('\r', '').trim()}\n`);
    fs.writeFileSync(path.join(ENGINE, 'built', 'THIRD-PARTY-LICENSES.txt'), parts.join(`\n${'-'.repeat(80)}\n\n`));
}

async function buildEngine() {
    fs.mkdirSync(path.join(ENGINE, 'built'), { recursive: true });
    await link(files('src', '.cpp'), [...LINK_ENGINE, '-o', 'built/engine.mjs']);
    if (EMSCRIPTEN) writeLicences();
    console.log('Built engine/built/engine.wasm.');
}

// ─── The tests ───────────────────────────────────────────────────────────────

async function test(words) {
    await link([...files('src', '.cpp').filter((file) => !file.endsWith('/engine.cpp')), ...files('tests', '.cpp')], [...LINK_TESTS, '-o', 'build/tests.cjs']);
    // Each process takes its share of the tests
    const parts = Array.from({ length: AT_ONCE }, (_, n) => run(process.execPath, [path.join(BUILD, 'tests.cjs'), `${n}/${AT_ONCE}`, ...words], ROOT));
    if ((await Promise.all(parts)).includes(false)) process.exit(1);
    console.log('All tests passed.');
}

const [task, ...words] = process.argv.slice(2);
if (task === 'test') await test(words); else await buildEngine();
