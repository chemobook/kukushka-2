# Browser installer

The English installer for Kukushka 2.0.24 is deployed with the GitHub Pages workflow. The build verifies the published release archive and the pinned ESP Web Tools package, then serves the firmware and the installer from the same origin.

Preview locally from the repository root:

```sh
python3 tools/build_installer_site.py /tmp/kukushka-installer-site
python3 -m http.server 8799 --bind 127.0.0.1 --directory /tmp/kukushka-installer-site
```

Open `http://127.0.0.1:8799` in desktop Chrome or Edge. Loopback is a secure context for Web Serial. The published installer uses HTTPS.
