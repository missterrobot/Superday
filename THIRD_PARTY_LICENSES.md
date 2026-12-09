# Third-party licenses

This note records redistribution obligations for the libraries the application is intended to ship or link. It is not a substitute for the upstream license texts. Confirm the installed Qt edition before a binary release.

## Qt 6

The application dynamically links Qt 6 Core, Gui, Qml, Quick, Quick Controls 2, Sql, Network, WebSockets, and Concurrent. Those modules are available under the GNU LGPL version 3, the GNU GPL version 3, or a commercial Qt license. This project does not use a commercial license and does not statically link Qt.

A release build must:

- keep Qt as shared libraries
- ship the corresponding Qt license texts and acknowledge Qt
- allow users to relink against a compatible Qt
- include the QML modules and platform plugins actually loaded (`platforms`, `qml`, image formats)

Qt modules are not all under the same terms. Do not add Qt Charts, Qt Wayland Compositor, or other separately licensed modules without checking that module's license. Qt Test is a build-time dependency only.

## Other libraries

| Component | How it is used | License |
| --- | --- | --- |
| zlib | PDF FlateDecode and DOCX inflate, dynamically linked | zlib license |
| libpulse | Linux capture, dynamically linked | LGPL-2.1-or-later |
| libsecret, GLib | Linux secret storage when headers are present, dynamically linked | LGPL-2.1-or-later |
| SQLite | Bundled inside Qt Sql | Public domain |
| poppler-utils (`pdftocairo`) | Optional external process for PDF page images. Not linked | GPL-2.0-or-later. Absence of the tool disables embedded page preview only |
| Qt PDF | Not used. GPL-3 or commercial, not LGPL | Not distributed |
| LayerShellQt | Runtime library may be used later for the KDE overlay | LGPL-2.1-or-later |
| libstdc++ / libgcc | Compiler runtime linked by GCC | GPL with the GCC runtime exception |
| OpenSSL libcrypto | Dynamic link of the system `libcrypto.so.3` for RS256 ID-token checks | Apache-2.0 |
| whisper.cpp 1.9.6 and ggml | Static link when `.deps/src/whisper.cpp` is present. GPU backends are not built | MIT. A binary distribution must ship that license text |

WASAPI, Credential Manager, and the Windows system libraries are operating-system components and are not redistributed.

## Application code

Project source written for Interview Copilot is not a Qt derivative. Do not copy Qt source into the tree. Document parsers are implemented here specifically to avoid linking Poppler, which is GPL.

No third-party font files or icons are vendored yet.
