"""Package the native payload as an unsigned MSIX for Microsoft Partner Center."""

import argparse
from pathlib import Path
from shutil import copyfile
import subprocess
import tempfile
from xml.sax.saxutils import escape, quoteattr

from PIL import Image, ImageDraw

from package import VERSION, payload


def write_logo(path, size):
    image = Image.new("RGBA", (size, size))
    draw = ImageDraw.Draw(image)
    offset = max(1, size // 20)
    draw.rounded_rectangle((offset, offset, size - offset - 1, size - offset - 1),
                           radius=size // 5, fill="#146245")
    for index, color in enumerate(("#ffffff", "#87d6a3", "#bfebcc", "#ffffff")):
        x = size * (27 + 25 * (index % 2)) // 100
        y = size * (27 + 25 * (index // 2)) // 100
        tile = size * 21 // 100
        draw.rounded_rectangle((x, y, x + tile, y + tile), radius=max(1, size // 24), fill=color)
    image.save(path)


def write_manifest(staging, options):
    manifest = rf'''<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10"
         xmlns:uap="http://schemas.microsoft.com/appx/manifest/uap/windows10"
         xmlns:rescap="http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities"
         IgnorableNamespaces="uap rescap">
  <Identity Name={quoteattr(options.name)} Publisher={quoteattr(options.publisher)}
            Version="{VERSION}.0" ProcessorArchitecture="x64" />
  <Properties>
    <DisplayName>{escape(options.display_name)}</DisplayName>
    <PublisherDisplayName>{escape(options.publisher_display_name)}</PublisherDisplayName>
    <Logo>Logos\Store.png</Logo>
  </Properties>
  <Dependencies>
    <TargetDeviceFamily Name="Windows.Desktop" MinVersion="10.0.17763.0" MaxVersionTested="10.0.22621.0" />
  </Dependencies>
  <Resources><Resource Language="en-us" /></Resources>
  <Applications>
    <Application Id="Occupation" Executable="occupation.exe" EntryPoint="Windows.FullTrustApplication">
      <uap:VisualElements DisplayName={quoteattr(options.display_name)} BackgroundColor="transparent"
                          Description="A workspace for tasks, calls, messages, docs, and browser tabs."
                          Square150x150Logo="Logos\Square150.png" Square44x44Logo="Logos\Square44.png" />
    </Application>
  </Applications>
  <Capabilities><rescap:Capability Name="runFullTrust" /></Capabilities>
</Package>
'''
    (staging / "AppxManifest.xml").write_text(manifest, encoding="utf-8")


def create_package(options):
    files = payload(options.bin)
    with tempfile.TemporaryDirectory(prefix="occupation-msix-") as directory:
        staging = Path(directory)
        for folder, names in files.items():
            target = staging / folder
            target.mkdir(exist_ok=True)
            for name in names:
                copyfile(options.bin / folder / name, target / name)

        logos = staging / "Logos"
        logos.mkdir()
        for name, size in (("Store.png", 50), ("Square44.png", 44), ("Square150.png", 150)):
            write_logo(logos / name, size)

        write_manifest(staging, options)
        subprocess.run((options.makeappx, "pack", "/d", staging, "/p", options.output),
                       check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bin", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--makeappx", default="makeappx.exe")
    parser.add_argument("--name", required=True, help="Package/Identity/Name from Partner Center")
    parser.add_argument("--publisher", required=True, help="Package/Identity/Publisher from Partner Center")
    parser.add_argument("--publisher-display-name", required=True)
    parser.add_argument("--display-name", default="Occupation")
    create_package(parser.parse_args())


if __name__ == "__main__":
    main()
