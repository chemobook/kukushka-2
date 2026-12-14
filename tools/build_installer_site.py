"""Build the static Kukushka web installer using the published USB release."""

import argparse
import base64
import hashlib
import io
import json
from pathlib import Path
import shlex
import shutil
import tarfile
from urllib.request import urlopen
from zipfile import ZipFile


ROOT = Path(__file__).resolve().parents[1]
SITE = ROOT / "site"
RELEASE_SHA256 = "1b70e6bc01fd739918193c26a3f4f563eeda04c1bddc3121bbd786ee3db6cb2c"
INSTALLER_URL = "https://registry.npmjs.org/esp-web-tools/-/esp-web-tools-10.5.2.tgz"
INSTALLER_SHA512 = "i5qsHv1bnrb/9gmKEN7qIaDTMOMy6OctrgFVXStrU2s79erY2Z7IKydveNk0eDhQTarfwyR4eXspOUIF6kYawg=="


def download(url):
    with urlopen(url, timeout=45) as response:
        return response.read()


def write_firmware(output, manifest, release):
    if hashlib.sha256(release).hexdigest() != RELEASE_SHA256:
        raise ValueError("Unexpected USB release SHA-256")
    builds = manifest["builds"]
    if len(builds) != 1 or builds[0]["chipFamily"] != "ESP32-S3":
        raise ValueError("The installer must target ESP32-S3")
    if manifest.get("new_install_prompt_erase") is not True:
        raise ValueError("Erasing device data must be optional")

    with ZipFile(io.BytesIO(release)) as bundle:
        flash_options, *files = bundle.read("flash_args").decode().splitlines()
        if shlex.split(flash_options) != ["--flash_mode", "dio", "--flash_freq", "80m", "--flash_size", "8MB"]:
            raise ValueError(f"Unexpected flash parameters: {flash_options}")
        expected = {name: int(offset, 16) for offset, name in map(str.split, files)}
        parts = builds[0]["parts"]
        if len(parts) != len(expected) or {part["path"]: part["offset"] for part in parts} != expected:
            raise ValueError("Installer offsets differ from release flash_args")
        for part in parts:
            name = part["path"]
            data = bundle.read(name)
            start = part["offset"]
            # ESP Web Tools erases at sector boundaries. Keep the entire NVS range untouched.
            end = (start + len(data) + 4095) // 4096 * 4096
            if end > 0x800000 or (start < 0x10000 and end > 0x9000):
                raise ValueError(f"{name} exceeds flash bounds or overlaps settings")
            # ESP Web Tools uses the release image header as-is.
            if start == 0 and data[:1] + data[2:4] != b"\xe9\x02\x3f":
                raise ValueError("Unexpected ESP-IDF bootloader header")
            target = output / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)


def write_installer(output):
    installer = download(INSTALLER_URL)
    integrity = base64.b64encode(hashlib.sha512(installer).digest()).decode()
    if integrity != INSTALLER_SHA512:
        raise ValueError("Unexpected ESP Web Tools package integrity")
    output.mkdir(parents=True, exist_ok=True)
    prefix = "package/dist/web/"
    with tarfile.open(fileobj=io.BytesIO(installer), mode="r:gz") as package:
        for member in package.getmembers():
            if member.isfile() and member.name.startswith(prefix):
                name = member.name.removeprefix(prefix)
                if Path(name).name != name:
                    raise ValueError(f"Unexpected installer asset path: {name}")
                (output / name).write_bytes(package.extractfile(member).read())
        (output / "LICENSE").write_bytes(package.extractfile("package/LICENSE").read())
    if not (output / "install-button.js").is_file():
        raise ValueError("ESP Web Tools install button is missing")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--release-zip", type=Path, help="Use a local copy of the published USB archive")
    args = parser.parse_args()
    manifest = json.loads((SITE / "manifest.json").read_text())
    version = manifest["version"]
    release_url = f"{manifest['release_url'].replace('/tag/', '/download/')}/kukushka-{version}-sticks3-usb.zip"
    release = args.release_zip.read_bytes() if args.release_zip else download(release_url)

    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    write_firmware(output / "firmware", manifest, release)
    write_installer(output / "vendor" / "esp-web-tools")
    for name in ("index.html", "styles.css", "site.js"):
        shutil.copyfile(SITE / name, output / name)
    shutil.copyfile(SITE / "manifest.json", output / "firmware" / "manifest.json")
    screens = output / "screens"
    screens.mkdir(exist_ok=True)
    for screenshot in (ROOT / "docs" / "assets" / "en").glob("*.png"):
        shutil.copyfile(screenshot, screens / screenshot.name)
    print(f"Built Kukushka {version} installer at {output}")


if __name__ == "__main__":
    main()
