# Release Compliance Checklist (Qt LGPL)

Use this checklist before shipping binaries.

- [ ] Qt is dynamically linked (no static Qt linking in shipped binaries).
- [ ] `LICENSES/qt/LGPL-3.0.txt` is bundled in the installer/app package.
- [ ] `LICENSES/qt/GPL-3.0.txt` is bundled in the installer/app package.
- [ ] `LICENSES/qt/QT_NOTICE.txt` is bundled in the installer/app package.
- [ ] About/Licenses UI text is present and accessible.
- [ ] `LGPL_SOURCE_OFFER.md` is included in the distribution package.
- [ ] The Qt version listed in docs matches shipped binaries.
- [ ] Any modified Qt binaries have corresponding modified Qt source available.
- [ ] EULA/store terms do not block reverse engineering for LGPL library debugging.
- [ ] EULA/store terms do not block replacement/relinking rights for LGPL Qt libraries.
- [ ] Distribution page includes links to license/source-offer instructions.
