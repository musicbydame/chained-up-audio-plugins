"""Build the macOS bundle and Dock icons from the Hub logo. Requires rsvg-convert and iconutil."""

from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET

HUB = Path(__file__).resolve().parents[1] / "hub"
ICONS = HUB / "src-tauri/icons"
LOGO = ET.parse(HUB / "public/assets/brand/hub.svg")
SYMBOL = LOGO.find("{*}g/{*}path").attrib["d"]
FROST = [stop.attrib["stop-color"] for stop in LOGO.findall(".//{*}stop")]
FINISHES = {
    "frost": FROST,
    "chrome": ["#e2d7ff", "#af93ff", "#7950de"],
    "lime": ["#e4ffa8", "#aef230", "#6bb00e"],
}


def render(target, size, colors):
    # The 824-unit face sits inside Apple's 1024-unit icon canvas.
    svg = f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024">
      <defs>
        <linearGradient id="face" x2="0" y2="1">
          <stop stop-color="#202633"/><stop offset=".5" stop-color="#10141d"/>
          <stop offset="1" stop-color="#07090f"/>
        </linearGradient>
        <linearGradient id="rim" x2="0" y2="1">
          <stop stop-color="#505769"/><stop offset="1" stop-color="#191d25"/>
        </linearGradient>
        <linearGradient id="mark" x2=".45" y2="1">
          <stop stop-color="{colors[0]}"/><stop offset=".46" stop-color="{colors[1]}"/>
          <stop offset="1" stop-color="{colors[2]}"/>
        </linearGradient>
      </defs>
      <path fill="url(#face)" stroke="url(#rim)" stroke-width="5"
        d="M393 102H631C848 102 922 176 922 393V631C922 848 848 922 631 922H393
           C176 922 102 848 102 631V393C102 176 176 102 393 102Z"/>
      <path transform="translate(192 192) scale(10)" fill="url(#mark)" d="{SYMBOL}"/>
    </svg>'''
    run(["rsvg-convert", "-w", str(size), "-o", target], input=svg.encode(), check=True)


if __name__ == "__main__":
    with TemporaryDirectory() as temp:
        folder = Path(temp) / "Hub.iconset"
        folder.mkdir()
        for points in (16, 32, 128, 256, 512):
            for scale, suffix in ((1, ""), (2, "@2x")):
                render(folder / f"icon_{points}x{points}{suffix}.png", points * scale, FROST)
        run(["iconutil", "-c", "icns", folder, "-o", ICONS / "icon.icns"], check=True)
    for finish, colors in FINISHES.items():
        render(ICONS / f"finish-{finish}.png", 512, colors)
