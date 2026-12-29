#!/usr/bin/env python3
"""Draws the phone app's line icons into assets/icons (then run tools/embed-icons.py).

The tab bar's five (each in pink for the open tab and in grey for the others) and the notices' icons (cyan), the white trophy of the promotion-complete panel, and the driver panel's round route badges. Drawn from small SVG paths with cairosvg (pip install cairosvg), 64 x 64, transparent."""
import cairosvg

PINK, GREY, CYAN = "#FF4E9B", "#8C93AD", "#5FE0EE"

PATHS = {
    "home": '<path d="M5 15L16 6l11 9v12H19v-8h-6v8H5z" fill="{c}"/>',
    "hotzones": '<path fill-rule="evenodd" d="M17 2c1 5 8 8.500 8 16.500a9 9 0 0 1-18 0c0-4 2-6.500 4-8.500 0 2.500 1 4 2.500 4.500C13 10 14 5.500 17 2z'
                'M16 26.500a4 4 0 0 0 4-4c0-2.500-2-4-3.500-6-1 2.500-4.500 3.500-4.500 6.500a4 4 0 0 0 4 3.500z" fill="{c}"/>',
    "promotions": '<path d="M4 12.500h5v8H6a2 2 0 0 1-2-2z M9 12.500L23 6v21L9 20.500z" fill="{c}" stroke="{c}" stroke-width="1.6" stroke-linejoin="round"/>'
                  '<path d="M11 22l1.500 5.200h2L13.200 22z" fill="{c}" stroke="{c}" stroke-width="1.6" stroke-linejoin="round"/>'
                  '<path d="M27 13.500v6" fill="none" stroke="{c}" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round"/>',
    "trophy": '<path d="M10 5h12v6a6 6 0 0 1-12 0z M10 7H5c0 5 3 7 5 7 M22 7h5c0 5-3 7-5 7 M16 17v5 M11 26h10" '
                'fill="none" stroke="{c}" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round"/>',
    "inbox": '<rect x="4" y="8" width="24" height="17" rx="3" fill="none" stroke="{c}" stroke-width="2.6"/>'
             '<path d="M5 10l11 8 11-8" fill="none" stroke="{c}" stroke-width="2.6" stroke-linejoin="round"/>',
    "me": '<circle cx="16" cy="11" r="5.5" fill="{c}"/><path d="M6 27c1-6 5-9 10-9s9 3 10 9z" fill="{c}"/>',
    "rain": '<path d="M9 20a6 6 0 0 1 1-12 8 8 0 0 1 15 3 4.5 4.5 0 0 1-1 9z" fill="{c}"/>'
            '<path d="M11 24l-2 4M17 24l-2 4M23 24l-2 4" stroke="{c}" stroke-width="2.4" stroke-linecap="round"/>',
    "evening": '<path d="M5 7h22L16 18z" fill="{c}" stroke="{c}" stroke-width="2.4" stroke-linejoin="round"/>'
               '<path d="M16 18v9M10 27.5h12M20 7l3.5-5" fill="none" stroke="{c}" stroke-width="2.4" stroke-linecap="round"/>',
    "beach": '<path d="M4 16a12 12 0 0 1 24 0z" fill="{c}"/>'
             '<path d="M16 3v24M5 28h22" stroke="{c}" stroke-width="2.4" stroke-linecap="round"/>',
    "cruise": '<path d="M3 18h26l-4 7H7z" fill="{c}"/><path d="M7 11h16v5H7zM11 6h8v4h-8z" fill="{c}"/>'
              '<path d="M4 29q3-2 6 0t6 0t6 0t6 0" fill="none" stroke="{c}" stroke-width="2" stroke-linecap="round"/>',
    "airport": '<path d="M16 2c1.4 0 2.2 1.8 2.2 4v6L29 19v3l-10.800-3.500V25l3.300 2.600V30L16 28.500 10.500 30v-2.400l3.300-2.600v-6.500'
               'L3 22v-3l10.800-7V6c0-2.200.8-4 2.200-4z" fill="{c}"/>',
    "rush": '<circle cx="16" cy="16" r="11.500" fill="none" stroke="{c}" stroke-width="2.6"/>'
            '<path d="M16 9v7l5 3.500" fill="none" stroke="{c}" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round"/>',
}


def draw(name, path, colour):
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 32 32">{path.format(c=colour)}</svg>'
    cairosvg.svg2png(bytestring=svg.encode(), write_to=f"assets/icons/{name}.png", output_width=64, output_height=64)


for tab in ("home", "hotzones", "promotions", "inbox", "me"):
    draw(f"tab_{tab}_on", PATHS[tab], PINK)
    draw(f"tab_{tab}_off", PATHS[tab], GREY)
draw("alert_rain", PATHS["rain"], CYAN)
for notice in ("evening", "beach", "cruise", "airport", "rush"):
    draw(f"alert_{notice}", PATHS[notice], CYAN)
draw("bonus_trophy", PATHS["trophy"], "#FFFFFF")  # the promotion-complete panel's tile

# The route's badges on the driver panel, drawn 26 px across: a cyan disc with a navy sign for the stop being driven to,
# a cyan ring and sign for the other. The signs are on a 24 x 24 grid, 15.5 px of the 26.
NAVY = "#161D36"
SIGNS = {
    "person": '<circle cx="12" cy="7.3" r="4.3" fill="{c}"/><path d="M3.8 21c0-5.2 3.4-7.8 8.2-7.8s8.2 2.6 8.2 7.8z" fill="{c}"/>',
    "pin": '<path fill-rule="evenodd" d="M12 1.8a7.8 7.8 0 0 0-7.8 7.8C4.2 15.2 12 22.5 12 22.5s7.8-7.3 7.8-12.9A7.8 7.8 0 0 0 '
           '12 1.8zM12 6.6a3 3 0 1 1 0 6 3 3 0 0 1 0-6z" fill="{c}"/>',
    "check": '<path d="M4.5 12.8l5 5L19.5 7" fill="none" stroke="{c}" stroke-width="3.2" stroke-linecap="round" stroke-linejoin="round"/>',
}


def badge(name, sign, filled):
    ground = f'<circle cx="13" cy="13" r="13" fill="{CYAN}"/>' if filled else \
        f'<circle cx="13" cy="13" r="12.25" fill="none" stroke="{CYAN}" stroke-width="1.5"/>'
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 26 26">{ground}' \
          f'<g transform="translate(5.25 5.25) scale({15.5 / 24})">{SIGNS[sign].format(c=NAVY if filled else CYAN)}</g></svg>'
    cairosvg.svg2png(bytestring=svg.encode(), write_to=f"assets/icons/{name}.png", output_width=64, output_height=64)


badge("badge_pickup", "person", True)
badge("badge_picked_up", "check", False)
badge("badge_dropoff_next", "pin", False)
badge("badge_dropoff", "pin", True)
