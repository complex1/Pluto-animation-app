PLUTO 1.38.1 FOR MACOS — QT RUNTIME NOTICE

This Apple silicon preview uses Qt Base 6.12.1, dynamically linked under
the GNU Lesser General Public License, version 3 (LGPLv3).
Copyright (C) The Qt Company Ltd. and other contributors.

Keep this directory with the application. The following files accompany it.

  LGPL-3.0-only.txt         GNU Lesser General Public License, version 3
  GPL-3.0-only.txt          GNU General Public License, version 3
  THIRD-PARTY-NOTICES.txt  Upstream credits and dependency license texts

These terms cover Qt and the identified third-party components. They do
not assign a license to the Pluto project. The Qt libraries are supplied
without warranty as described in the accompanying licenses.

INCLUDED RUNTIME

In Pluto-1.38.1.app/Contents/Frameworks/
  QtCore.framework
  QtDBus.framework
  QtGui.framework
  QtNetwork.framework
  QtWidgets.framework

In Pluto-1.38.1.app/Contents/PlugIns/
  imageformats/libqgif.dylib
  imageformats/libqico.dylib
  imageformats/libqjpeg.dylib
  networkinformation/libqapplenetworkinformation.dylib
  platforms/libqcocoa.dylib
  platforms/libqoffscreen.dylib
  styles/libqmacstyle.dylib
  tls/libqcertonlybackend.dylib
  tls/libqopensslbackend.dylib
  tls/libqsecuretransportbackend.dylib

The application loads these libraries at runtime. The copy in this preview
was deployed for macOS and signed locally. No Qt source patches were made
for Pluto. This download does not bundle FFmpeg.

QT SOURCE CODE

Download the exact Qt Base 6.12.1 source archive, including Qt's build
scripts and bundled dependency sources, directly from the Qt archive.

https://download.qt.io/archive/qt/6.12/6.12.1/submodules/qtbase-everywhere-src-6.12.1.tar.xz

SHA-256 of qtbase-everywhere-src-6.12.1.tar.xz
cd837bb9fd631e20439a04eaa0c2f252f19ad92fdf5adf10229d0fbc2fab2d53

The macOS SDK identifies qtbase revision
5af1a37e31a869cd6eb8a73d82e2c71a450e6634.
The license files here are from LICENSES/ in that archive.

REPLACING THE QT LIBRARIES

You may modify Qt and use compatible replacements. The LGPLv3 permits
reverse engineering of the combined work to debug those modifications.
See section 4 of LGPL-3.0-only.txt. A replacement must retain a compatible
interface and support the CPU architecture used by this application.

1. Quit Pluto. Keep the original intact. Make a separate local copy named
   Pluto-local.app and work on that copy. In Finder, choose Show Package
   Contents to open its Contents directory.

2. Prepare a shared macOS framework build of Qt Base with arm64 support.
   Start from the archive above to modify the same version. Use the
   release configuration with framework packaging and include Core, Gui,
   Widgets, Network, DBus and the listed plugins. Keep the frameworks and plugins
   from the same build. Qt's build and deployment guides are available at

   https://doc.qt.io/qt-6/macos-building.html
   https://doc.qt.io/qt-6/macos-deployment.html

3. Substitute the matching frameworks in Contents/Frameworks and plugins
   in Contents/PlugIns using the exact names and folders listed above.
   Preserve the framework symlinks, resources and Versions/A structure.
   The application includes an @executable_path/../Frameworks run path.
   Use @rpath install names for the corresponding Qt libraries or deploy
   them with the matching macdeployqt tool. Inspect dependencies with
   otool -L on the executable, replacement libraries and plugins.

4. Replacing code changes the signature. For local testing, from the
   directory containing your modified copy, sign and verify it using the
   macOS command-line tools. The preview uses an ad hoc signature. No
   developer identity or publisher signing key is needed for this step.

   codesign --force --deep --sign - "Pluto-local.app"
   codesign --verify --deep --strict --verbose "Pluto-local.app"

5. Launch the modified copy in a macOS desktop session.

   open -n "Pluto-local.app"

   If the runtime fails to load a plugin, run this command in Terminal to
   inspect the plugin search paths and any missing libraries.

   QT_DEBUG_PLUGINS=1 "./Pluto-local.app/Contents/MacOS/Pluto"

   Test the modified runtime with a copy of an animation project.
