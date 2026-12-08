# OpenDJI colour-decoder fix

`colour-fix.patch` changes OpenDJI (https://github.com/LAP87/OpenDJI) files `sdr/fm_cvbs_demod.c`, `sdr/fm_cvbs_demod.h`
and `sdr/s2_sdr_daemon.c`. Apply in an OpenDJI checkout prepared as in `../notes/reproduce.md`:

```
cd OpenDJI && patch -p1 < /path/to/free-visor/decoder/colour-fix.patch && cd sdr && ./build.sh
```

What it does and how it was proven: `../notes/decoder-colour-fix.md`. The patched files remain under OpenDJI's MIT licence:

```
MIT License

Copyright (c) 2026 LAP87

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
