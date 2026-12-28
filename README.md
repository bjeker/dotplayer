# Dotplayer

A dark, cover-art-first music player for your own files. It comes in two versions:

| | Web app (PWA) | Windows app |
|---|---|---|
| Runs in | A browser, installable | Windows 10 or 11 (64-bit) |
| Formats | What your browser can play | FLAC, WAV, MP3 |
| Bit-perfect output | No | Yes, in exclusive mode with lossless files |
| Online cover lookup | Optional | None (fully offline) |
| Source | Repository root | [`windows/`](windows/) |

## Windows app

[Download the latest release](https://github.com/bjeker/dotplayer/releases/latest),
unzip `Dotplayer-Windows.zip` and run `Dotplayer.exe`. There is nothing to install.

- The app is not code-signed, so Windows SmartScreen may warn you
  (**More info** > **Run anyway**).
- The line under the song title shows whether playback is really bit-perfect.
- Usage, settings and troubleshooting: [`windows/README.txt`](windows/README.txt).

### Build and release

- Build with MinGW-w64: `sh windows/build.sh`
- Run the tests on Linux: `sh windows/tests/run.sh`
- Publishing a GitHub release runs `.github/workflows/windows-release.yml`, which
  builds the app and attaches the zip and its SHA-256 checksum to the release.

## Web app

### Files

| File | Purpose |
|---|---|
| `index.html` | Page layout |
| `css/styles.css` | All styling |
| `js/dom.js` | Small page helpers |
| `js/storage.js` | Saved folder, covers and settings |
| `js/dots.js` | Dot lettering, icons, placeholder art |
| `js/tags.js` | Reads song tags and embedded covers |
| `js/library.js` | Builds and shows albums and songs |
| `js/covers.js` | Optional online covers |
| `js/player.js` | Playback and controls |
| `js/visualizer.js` | Visualizer |
| `js/app.js` | Folder picking and start-up |
| `sw.js` | Offline support (bump `CACHE` and list new files when changing) |
| `_headers` | Security headers (Netlify, Cloudflare Pages) |

### Run

Upload the web files to any HTTPS static host, then use "Install app" or
"Add to Home Screen". To test locally: `python3 -m http.server 8000`

### Update

Replace the hosted files. If the name or colors look old, remove the app from
your Home Screen and install it again.

### Privacy

Music stays on your device. "Get missing covers" sends only album and artist
names to musicbrainz.org and coverartarchive.org. You can turn it off again.
"Forget saved data" erases the remembered folder, covers and settings.

### Hosting safely

Give the app its own address (not a subfolder shared with other web apps).
Apps on the same address can read each other's saved data.
