# Syphon (vendored)

Source of the Syphon framework, used on macOS for the SHARE button on Theia's Output module.

- Upstream: https://github.com/Syphon/Syphon-Framework
- Version: tag `5` (the same code as the Syphon SDK 5 framework)
- License: BSD 2-Clause, see `License.txt` in this folder

The files are unmodified. They are compiled straight into the plugin (see the Makefile) with
`SYPHON_UNIQUE_CLASS_NAME_PREFIX=Theia`, Syphon's own switch for embedding it in a plug-in: every
Objective-C class gets a `Theia` prefix so it cannot clash with another copy of Syphon loaded
into the same Rack process.

`TheiaSyphonPrefix.h` is the only file added: it stands in for the prefix header Xcode would apply.
