#Dotplayer (PWA)

# FILES
index.html page layout
css/styles.css all styling
js/dom.js small page helpers
js/storage.js saved folder, covers and settings
js/dots.js dot lettering, icons, placeholder art
js/tags.js reads song tags and embedded covers
js/library.js builds and shows albums and songs
js/covers.js optional online covers
js/player.js playback and controls
js/visualizer.js visualizer
js/app.js folder picking and start-up
sw.js offline support (bump CACHE and list new files when changing)
\_headers security headers (Netlify, Cloudflare Pages)

# RUN
Upload the folder to any HTTPS static host, then use "Install app" or
"Add to Home Screen". To test locally: python3 -m http.server 8000

# UPDATE
Replace the hosted files. If the name or colors look old, remove the app from
your Home Screen and install it again.

# PRIVACY
Music stays on your device. "Get missing covers" sends only album and artist
names to musicbrainz.org and coverartarchive.org. You can turn it off again.
"Forget saved data" erases the remembered folder, covers and settings.

# HOSTING SAFELY
Give the app its own address (not a subfolder shared with other web apps).
Apps on the same address can read each other's saved data.
