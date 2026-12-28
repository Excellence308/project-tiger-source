# Blam Network's tiger packages (copy)

The source of poodle, gibbon and BullShcript by Codie and Blam Network, from https://github.com/Blam-Network/tiger at commit
82c57cb482767e0ba07030e988b7bfaa6b1a4bd9; only links to left-out pages in LANGUAGE.md were taken out. Changed since: a `static_array` is no longer than declared (instance_building.ts). That repository is no longer public, so the mission sandbox, the script
tests and the releases build from this copy. Left out: the other packages, the tests, the readmes and pictures and the editor extension.

Each package declares the MIT licence in its `package.json`, names no copyright holder and ships no licence file. The terms:

MIT License

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

Build: `npm ci --ignore-scripts`, then `npm run build -w @blamnetwork/poodle -w @blamnetwork/gibbon -w @blamnetwork/bullshcript`.
