# Third-party notices

Power Budget Tool V2 uses Qt 6.10.1 dynamically. The Windows package produced
for version 1.0 contains Qt Core, GUI, Network, SVG and Widgets. It also contains
Qt's Windows platform, modern Windows style, SVG icon, GIF/ICO/JPEG/SVG image,
touch input, Windows network information and Schannel/certificate TLS plugins.

Qt is available under commercial and open-source licences. The application is
built against the open-source distribution under the GNU Lesser General Public
License version 3 and remains dynamically linked so users can replace the Qt
libraries. Qt copyright and detailed module-level licensing information are
available from [The Qt Company](https://www.qt.io/licensing/open-source-lgpl-obligations)
and in the Qt source distribution.

The package also contains the MinGW GCC runtime libraries (`libgcc`,
`libstdc++`, and `libwinpthread`), Qt's software OpenGL renderer, and Microsoft's
redistributable `D3Dcompiler_47.dll`. Runtime files copied by Qt's deployment
tool retain their respective copyright and licence terms.

The `licenses` directory contains the LGPL 3.0, GPL 3.0, Qt licence and
copyright notices, GCC Runtime Library Exception, and MinGW-w64 runtime notices
available with the toolchain used to create the package. Microsoft redistributable
components remain governed by the applicable Microsoft software licence terms.

## Clipper2

The ODB++ copper polygon engine embeds Clipper2 by Angus Johnson, obtained from
<https://github.com/AngusJohnson/Clipper2>. Clipper2 is distributed under the
Boost Software License 1.0. Its copyright headers are retained in the vendored
sources and the complete licence text is installed as `licenses/BSL-1.0.txt`.
