# QR Code generator

The Windows and Android encoders use Project Nayuki's [QR Code generator](https://github.com/nayuki/QR-Code-generator/tree/9a217d443937f60cc56c1458c39a211d7f2d3af5) under the MIT license. Both applications include the license.

- Windows bundles `qrcodegen.js`, compiled from upstream `typescript-javascript/qrcodegen.ts` using TypeScript 5.9.3 with `--target es2017 --strict --outFile qrcodegen.js`.
- Android includes the four core Java files from upstream `java/src/main/java/io/nayuki/qrcodegen/`. The optional advanced segment optimizer is unused.
- Whitespace is normalized. No network service or camera permission is required.
