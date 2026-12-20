#!/usr/bin/env python3
"""
Generate the print-ready US Letter Owner's Manual PDF and standalone SVG assets
for Absurdly Accurate Clock — Consumer Edition (AAC-CE v1.0.0).

Usage:
    python3 docs/owners-manual/build_manual.py

Inputs:
    docs/owners-manual/manual_content.json  (editable structured text source)

Outputs:
    docs/owners-manual/AAC-CE-Owners-Manual-v1.0.pdf
    docs/owners-manual/assets/*.svg         (standalone vector diagram assets)
"""

import json
import math
import os
from pathlib import Path

from reportlab.graphics import renderSVG
from reportlab.graphics.shapes import (
    Circle,
    Drawing,
    Group,
    Line,
    Polygon,
    PolyLine,
    Rect,
    String,
)
from reportlab.lib import colors
from reportlab.lib.enums import TA_CENTER, TA_LEFT, TA_RIGHT
from reportlab.lib.pagesizes import letter
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.units import inch
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (
    BaseDocTemplate,
    Frame,
    KeepTogether,
    NextPageTemplate,
    PageBreak,
    PageTemplate,
    Paragraph,
    Spacer,
    Table,
    TableStyle,
)

# ---------------------------------------------------------------------------
# Paths & monochrome laser palette
# ---------------------------------------------------------------------------
HERE = Path(__file__).resolve().parent
CONTENT_PATH = HERE / "manual_content.json"
ASSETS_DIR = HERE / "assets"
PDF_PATH = HERE / "AAC-CE-Owners-Manual-v1.0.pdf"

BLACK = colors.HexColor("#000000")
CHARCOAL = colors.HexColor("#222222")
DARK_GRAY = colors.HexColor("#444444")
MID_GRAY = colors.HexColor("#666666")
RULE_GRAY = colors.HexColor("#B8B8B8")
LIGHT_GRAY = colors.HexColor("#DCDCDC")
TINT_BG = colors.HexColor("#F2F2F2")
WHITE = colors.HexColor("#FFFFFF")

PAGE_W, PAGE_H = letter  # 612 x 792 pt (8.5 x 11 in)
MARGIN_X = 0.78 * inch
MARGIN_TOP = 0.78 * inch
MARGIN_BOT = 0.74 * inch
CONTENT_W = PAGE_W - 2 * MARGIN_X

# Exact 5x7 variable-width glyph bitmaps from include/compact_clock_font.hpp
COMPACT_FONT = {
    "0": (5, [0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E]),
    "1": (3, [0x02, 0x06, 0x02, 0x02, 0x02, 0x02, 0x07]),
    "2": (5, [0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F]),
    "3": (5, [0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E]),
    "4": (5, [0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02]),
    "5": (5, [0x1F, 0x10, 0x10, 0x1E, 0x01, 0x11, 0x0E]),
    "6": (5, [0x0E, 0x11, 0x10, 0x1E, 0x11, 0x11, 0x0E]),
    "7": (5, [0x1E, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08]),
    "8": (5, [0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E]),
    "9": (5, [0x0E, 0x11, 0x11, 0x0F, 0x01, 0x11, 0x0E]),
    ":": (1, [0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00]),
}


def register_fonts():
    font_dir = Path("/usr/share/fonts/truetype/liberation")
    mapping = {
        "LibSans": "LiberationSans-Regular.ttf",
        "LibSans-Bold": "LiberationSans-Bold.ttf",
        "LibSans-Italic": "LiberationSans-Italic.ttf",
        "LibSans-BoldItalic": "LiberationSans-BoldItalic.ttf",
        "LibMono": "LiberationMono-Regular.ttf",
    }
    for name, fname in mapping.items():
        path = font_dir / fname
        if path.exists():
            pdfmetrics.registerFont(TTFont(name, str(path)))
        else:
            raise FileNotFoundError(f"Required font not found: {path}")
    pdfmetrics.registerFontFamily(
        "LibSans",
        normal="LibSans",
        bold="LibSans-Bold",
        italic="LibSans-Italic",
        boldItalic="LibSans-BoldItalic",
    )


def text_pixels(text):
    """Return set of (x, y) logical pixels for centered text on 32x8 panel."""
    total_w = sum(COMPACT_FONT[c][0] for c in text) + max(0, len(text) - 1)
    start_x = (32 - total_w) // 2
    pts = set()
    cursor = start_x
    for ch in text:
        w, rows = COMPACT_FONT[ch]
        for y, mask in enumerate(rows):
            for col in range(w):
                if mask & (1 << (w - 1 - col)):
                    pts.add((cursor + col, y))
        cursor += w + 1
    return pts, start_x, total_w


# ---------------------------------------------------------------------------
# Vector Diagrams (built as ReportLab Drawings; exported to SVG + embedded)
# ---------------------------------------------------------------------------
def build_cover_display_drawing(width=CONTENT_W):
    """Minimalist architectural line-art schematic of the 32x8 LED display."""
    cell = 11.5
    gap = 1.6
    step = cell + gap
    grid_w = 32 * step - gap
    grid_h = 8 * step - gap
    pad_x = 18
    pad_y = 18
    frame_w = grid_w + 2 * pad_x
    frame_h = grid_h + 2 * pad_y
    h = frame_h + 30
    d = Drawing(width, h)

    ox = (width - frame_w) / 2.0
    oy = 22.0

    # Clean double-line schematic display frame (no invented enclosure geometry)
    d.add(
        Rect(
            ox - 5,
            oy - 5,
            frame_w + 10,
            frame_h + 10,
            rx=6,
            ry=6,
            fillColor=WHITE,
            strokeColor=CHARCOAL,
            strokeWidth=1.4,
        )
    )
    d.add(
        Rect(
            ox,
            oy,
            frame_w,
            frame_h,
            rx=3,
            ry=3,
            fillColor=WHITE,
            strokeColor=RULE_GRAY,
            strokeWidth=0.75,
        )
    )

    lit_time, _, _ = text_pixels("10:15")
    gx0 = ox + pad_x
    gy_top = oy + frame_h - pad_y

    for y in range(8):
        for x in range(32):
            cx = gx0 + x * step + cell / 2.0
            cy = gy_top - y * step - cell / 2.0
            r = cell * 0.41
            if (x, y) in lit_time:
                d.add(
                    Circle(
                        cx, cy, r, fillColor=CHARCOAL, strokeColor=BLACK, strokeWidth=0.6
                    )
                )
            elif x == 14 and y == 7:  # Day 15 blue marker (neutral mid-month example)
                d.add(
                    Circle(
                        cx, cy, r, fillColor=DARK_GRAY, strokeColor=BLACK, strokeWidth=1.0
                    )
                )
                d.add(Circle(cx, cy, r * 0.42, fillColor=WHITE, strokeColor=WHITE))
            elif x == 31 and y == 4:  # GPS health green (normal lock)
                d.add(
                    Circle(
                        cx, cy, r, fillColor=MID_GRAY, strokeColor=BLACK, strokeWidth=1.0
                    )
                )
            elif x == 31 and y == 3:  # Holdover off
                d.add(
                    Circle(
                        cx,
                        cy,
                        r,
                        fillColor=WHITE,
                        strokeColor=DARK_GRAY,
                        strokeWidth=0.75,
                        strokeDashArray=[1.5, 1.2],
                    )
                )
            else:
                d.add(
                    Circle(
                        cx, cy, r * 0.78, fillColor=WHITE, strokeColor=LIGHT_GRAY, strokeWidth=0.5
                    )
                )

    d.add(
        String(
            width / 2.0,
            4,
            "Schematic view of the 32 × 8 LED display showing 10:15 (Day 15, GPS locked)",
            fontName="LibSans-Italic",
            fontSize=8.5,
            fillColor=MID_GRAY,
            textAnchor="middle",
        )
    )
    return d


def build_setup_drawing(width=CONTENT_W):
    """Clean 3-node monochrome connection schematic for Getting Started."""
    h = 114
    d = Drawing(width, h)

    box_w = 138
    box_h = 58
    cy = 52
    left_x = 6
    mid_x = (width - box_w) / 2.0
    right_x = width - box_w - 6

    def draw_box(x, title, sub1, sub2):
        d.add(
            Rect(
                x,
                cy - box_h / 2.0,
                box_w,
                box_h,
                rx=4,
                ry=4,
                fillColor=WHITE,
                strokeColor=CHARCOAL,
                strokeWidth=1.0,
            )
        )
        d.add(
            String(
                x + box_w / 2.0,
                cy + 14,
                title,
                fontName="LibSans-Bold",
                fontSize=9,
                fillColor=BLACK,
                textAnchor="middle",
            )
        )
        d.add(
            String(
                x + box_w / 2.0,
                cy - 1,
                sub1,
                fontName="LibSans",
                fontSize=8,
                fillColor=DARK_GRAY,
                textAnchor="middle",
            )
        )
        d.add(
            String(
                x + box_w / 2.0,
                cy - 14,
                sub2,
                fontName="LibSans",
                fontSize=8,
                fillColor=DARK_GRAY,
                textAnchor="middle",
            )
        )

    # Small signal arcs above left box (GPS sky reception)
    ax = left_x + box_w / 2.0
    ay = cy + box_h / 2.0 + 4
    for radius in (5, 9, 13):
        pts = []
        for deg in range(35, 146, 15):
            rad = math.radians(deg)
            pts.extend([ax + radius * math.cos(rad), ay + radius * math.sin(rad)])
        d.add(PolyLine(pts, strokeColor=DARK_GRAY, strokeWidth=0.85))
    d.add(
        String(
            ax,
            ay + 15,
            "GPS Satellites",
            fontName="LibSans-Italic",
            fontSize=7.5,
            fillColor=MID_GRAY,
            textAnchor="middle",
        )
    )

    draw_box(left_x, "External GPS Antenna", "Place near a window", "with clear sky view")
    draw_box(mid_x, "Absurdly Accurate Clock", "32 × 8 LED Display", "Automatic Eastern Time")
    draw_box(right_x, "12 V DC Power Adapter", "Supplied with clock", "Standard wall outlet")

    # Connecting lines with crisp arrowheads pointing into the clock
    y_line = cy
    l_start = left_x + box_w
    l_end = mid_x - 3
    d.add(Line(l_start, y_line, l_end, y_line, strokeColor=CHARCOAL, strokeWidth=1.1))
    d.add(
        Polygon(
            [l_end, y_line, l_end - 6, y_line + 3, l_end - 6, y_line - 3],
            fillColor=CHARCOAL,
            strokeColor=CHARCOAL,
        )
    )
    d.add(
        String(
            (l_start + l_end) / 2.0,
            y_line + 6,
            "Antenna",
            fontName="LibSans",
            fontSize=7.2,
            fillColor=MID_GRAY,
            textAnchor="middle",
        )
    )
    d.add(
        String(
            (l_start + l_end) / 2.0,
            y_line - 11,
            "cable",
            fontName="LibSans",
            fontSize=7.2,
            fillColor=MID_GRAY,
            textAnchor="middle",
        )
    )

    r_start = right_x
    r_end = mid_x + box_w + 3
    d.add(Line(r_start, y_line, r_end, y_line, strokeColor=CHARCOAL, strokeWidth=1.1))
    d.add(
        Polygon(
            [r_end, y_line, r_end + 6, y_line + 3, r_end + 6, y_line - 3],
            fillColor=CHARCOAL,
            strokeColor=CHARCOAL,
        )
    )
    d.add(
        String(
            (r_start + r_end) / 2.0,
            y_line + 6,
            "12 V DC",
            fontName="LibSans",
            fontSize=7.2,
            fillColor=MID_GRAY,
            textAnchor="middle",
        )
    )
    d.add(
        String(
            (r_start + r_end) / 2.0,
            y_line - 11,
            "power",
            fontName="LibSans",
            fontSize=7.2,
            fillColor=MID_GRAY,
            textAnchor="middle",
        )
    )

    d.add(
        String(
            width / 2.0,
            8,
            "No Wi-Fi, internet connection, buttons, or manual time setting required.",
            fontName="LibSans-Italic",
            fontSize=8,
            fillColor=MID_GRAY,
            textAnchor="middle",
        )
    )
    return d


def build_display_layout_drawing(width=CONTENT_W):
    """Full-width annotated 32x8 LED matrix diagram with exact 5x7 font."""
    cell = 12.2
    gap = 1.6
    step = cell + gap
    grid_w = 32 * step - gap
    grid_h = 8 * step - gap
    h = 258
    d = Drawing(width, h)

    gx0 = (width - grid_w) / 2.0
    gy_bot = 88.0
    gy_top = gy_bot + grid_h

    # Outer bezel box
    d.add(
        Rect(
            gx0 - 7,
            gy_bot - 7,
            grid_w + 14,
            grid_h + 14,
            rx=4,
            ry=4,
            fillColor=WHITE,
            strokeColor=CHARCOAL,
            strokeWidth=1.2,
        )
    )

    lit_time, start_x, _ = text_pixels("10:15")

    # Subtle shaded band behind bottom day row (cols 0..30) to visually group it
    d.add(
        Rect(
            gx0 - 2,
            gy_bot - 2,
            31 * step - gap + 4,
            cell + 4,
            rx=2,
            ry=2,
            fillColor=TINT_BG,
            strokeColor=RULE_GRAY,
            strokeWidth=0.5,
        )
    )

    # Highlight box around the two right-edge status indicators (col 31, rows 3 & 4)
    st_x = gx0 + 31 * step
    st_y_bot = gy_top - 5 * step + gap
    d.add(
        Rect(
            st_x - 2,
            st_y_bot - 2,
            cell + 4,
            2 * step - gap + 4,
            rx=2,
            ry=2,
            fillColor=TINT_BG,
            strokeColor=CHARCOAL,
            strokeWidth=0.8,
        )
    )

    for y in range(8):
        for x in range(32):
            cx = gx0 + x * step + cell / 2.0
            cy = gy_top - y * step - cell / 2.0
            r = cell * 0.40
            if (x, y) in lit_time:
                d.add(
                    Circle(
                        cx, cy, r, fillColor=CHARCOAL, strokeColor=BLACK, strokeWidth=0.6
                    )
                )
            elif x == 14 and y == 7:  # Day 15 (Blue)
                d.add(
                    Circle(
                        cx, cy, r, fillColor=DARK_GRAY, strokeColor=BLACK, strokeWidth=1.1
                    )
                )
                d.add(Circle(cx, cy, r * 0.42, fillColor=WHITE, strokeColor=WHITE))
            elif x == 31 and y == 4:  # Lower GPS health
                d.add(
                    Circle(
                        cx, cy, r, fillColor=MID_GRAY, strokeColor=BLACK, strokeWidth=1.0
                    )
                )
            elif x == 31 and y == 3:  # Upper holdover (off)
                d.add(
                    Circle(
                        cx,
                        cy,
                        r,
                        fillColor=WHITE,
                        strokeColor=BLACK,
                        strokeWidth=0.9,
                        strokeDashArray=[1.6, 1.2],
                    )
                )
            else:
                d.add(
                    Circle(
                        cx,
                        cy,
                        r * 0.74,
                        fillColor=WHITE,
                        strokeColor=RULE_GRAY,
                        strokeWidth=0.45,
                    )
                )

    # Day position scale numbers under the bottom row
    for day in (1, 5, 10, 15, 20, 25, 31):
        cx = gx0 + (day - 1) * step + cell / 2.0
        d.add(
            String(
                cx,
                gy_bot - 17,
                str(day),
                fontName="LibSans-Bold" if day == 15 else "LibSans",
                fontSize=7,
                fillColor=BLACK if day == 15 else MID_GRAY,
                textAnchor="middle",
            )
        )

    # --- Top callouts: Hours, Colon, Minutes ---
    # Hours ("10") span x=5..13 -> center x=9.5
    # Colon (":") at x=15
    # Minutes ("15") span x=17..25 -> center x=21.5
    top_y = gy_top + 11
    lbl_y = gy_top + 38

    def bracket(x1_col, x2_col, label, sublabel, tx_shift=0.0):
        x1 = gx0 + x1_col * step
        x2 = gx0 + x2_col * step + cell
        xm = (x1 + x2) / 2.0
        d.add(Line(x1, top_y, x2, top_y, strokeColor=CHARCOAL, strokeWidth=0.8))
        d.add(Line(x1, top_y, x1, top_y - 4, strokeColor=CHARCOAL, strokeWidth=0.8))
        d.add(Line(x2, top_y, x2, top_y - 4, strokeColor=CHARCOAL, strokeWidth=0.8))
        d.add(Line(xm, top_y, xm + tx_shift, lbl_y - 14, strokeColor=CHARCOAL, strokeWidth=0.75))
        d.add(
            String(
                xm + tx_shift,
                lbl_y,
                label,
                fontName="LibSans-Bold",
                fontSize=8.5,
                fillColor=BLACK,
                textAnchor="middle",
            )
        )
        d.add(
            String(
                xm + tx_shift,
                lbl_y - 10,
                sublabel,
                fontName="LibSans",
                fontSize=7.5,
                fillColor=DARK_GRAY,
                textAnchor="middle",
            )
        )

    bracket(start_x, start_x + 8, "Hours", "(Warm White)", tx_shift=-16)
    # Colon leader
    col_x = gx0 + (start_x + 10) * step + cell / 2.0
    d.add(Line(col_x, top_y - 4, col_x, lbl_y - 14, strokeColor=CHARCOAL, strokeWidth=0.75))
    d.add(
        String(
            col_x,
            lbl_y,
            "Colon",
            fontName="LibSans-Bold",
            fontSize=8.5,
            fillColor=BLACK,
            textAnchor="middle",
        )
    )
    d.add(
        String(
            col_x,
            lbl_y - 10,
            "(Warm White)",
            fontName="LibSans",
            fontSize=7.5,
            fillColor=DARK_GRAY,
            textAnchor="middle",
        )
    )
    bracket(start_x + 12, start_x + 20, "Minutes", "(Warm White)", tx_shift=14)

    # --- Bottom-left callout: Day-of-Month Indicator ---
    day15_x = gx0 + 14 * step + cell / 2.0
    d.add(Line(day15_x, gy_bot - 21, day15_x, 42, strokeColor=CHARCOAL, strokeWidth=0.8))
    d.add(Line(day15_x, 42, day15_x - 36, 42, strokeColor=CHARCOAL, strokeWidth=0.8))
    d.add(
        String(
            day15_x - 40,
            44,
            "Day-of-Month Indicator (Blue)",
            fontName="LibSans-Bold",
            fontSize=8.5,
            fillColor=BLACK,
            textAnchor="end",
        )
    )
    d.add(
        String(
            day15_x - 40,
            33,
            "Bottom row: days 1–31 left to right",
            fontName="LibSans",
            fontSize=7.5,
            fillColor=DARK_GRAY,
            textAnchor="end",
        )
    )
    d.add(
        String(
            day15_x - 40,
            23,
            "(Example shows Day 15 lit)",
            fontName="LibSans-Italic",
            fontSize=7.3,
            fillColor=MID_GRAY,
            textAnchor="end",
        )
    )

    # --- Bottom-right callouts: Upper Holdover & Lower GPS Health ---
    r_edge_x = gx0 + 31 * step + cell / 2.0
    upper_y = gy_top - 3 * step - cell / 2.0
    lower_y = gy_top - 4 * step - cell / 2.0

    # Upper holdover routed cleanly right then down
    d.add(
        PolyLine(
            [r_edge_x + 7, upper_y, width - 8, upper_y, width - 8, 52, width - 16, 52],
            strokeColor=CHARCOAL,
            strokeWidth=0.8,
        )
    )
    d.add(
        String(
            width - 20,
            54,
            "Upper Right: Holdover Indicator",
            fontName="LibSans-Bold",
            fontSize=8.2,
            fillColor=BLACK,
            textAnchor="end",
        )
    )
    d.add(
        String(
            width - 20,
            43.5,
            "Off  /  Slowly Breathing Red  /  Flashing Red",
            fontName="LibSans",
            fontSize=7.3,
            fillColor=DARK_GRAY,
            textAnchor="end",
        )
    )

    # Lower GPS health routed cleanly right then down below upper label
    d.add(
        PolyLine(
            [r_edge_x + 7, lower_y, width - 2, lower_y, width - 2, 23, width - 16, 23],
            strokeColor=CHARCOAL,
            strokeWidth=0.8,
        )
    )
    d.add(
        String(
            width - 20,
            25,
            "Lower Right: GPS Health Indicator",
            fontName="LibSans-Bold",
            fontSize=8.2,
            fillColor=BLACK,
            textAnchor="end",
        )
    )
    d.add(
        String(
            width - 20,
            14.5,
            "Green (5+ sat)  /  Amber (4 sat)  /  Red (unqualified)",
            fontName="LibSans",
            fontSize=7.3,
            fillColor=DARK_GRAY,
            textAnchor="end",
        )
    )

    return d


def build_status_indicators_drawing(width=CONTENT_W):
    """Zoomed monochrome schematic of the two right-edge indicators & waveforms."""
    h = 128
    d = Drawing(width, h)

    # Outer frame
    d.add(
        Rect(
            0,
            0,
            width,
            h,
            rx=4,
            ry=4,
            fillColor=WHITE,
            strokeColor=RULE_GRAY,
            strokeWidth=0.8,
        )
    )

    # Left panel: zoomed right edge of display showing exact stacked pixels
    d.add(
        String(
            74,
            h - 16,
            "Right Edge (Zoomed)",
            fontName="LibSans-Bold",
            fontSize=8.5,
            fillColor=BLACK,
            textAnchor="middle",
        )
    )
    zx = 46
    zy_top = h - 30
    step = 11.5
    for row in range(8):
        for col in range(3):
            cx = zx + col * step
            cy = zy_top - row * step
            if col == 2 and row == 3:  # Upper Holdover
                d.add(
                    Circle(
                        cx,
                        cy,
                        4.5,
                        fillColor=WHITE,
                        strokeColor=BLACK,
                        strokeWidth=1.2,
                        strokeDashArray=[2, 1.3],
                    )
                )
            elif col == 2 and row == 4:  # Lower GPS Health
                d.add(
                    Circle(
                        cx, cy, 4.5, fillColor=CHARCOAL, strokeColor=BLACK, strokeWidth=1.1
                    )
                )
            else:
                d.add(
                    Circle(
                        cx, cy, 3.2, fillColor=WHITE, strokeColor=LIGHT_GRAY, strokeWidth=0.55
                    )
                )

    # Labels pointing right from zoomed pixels
    px_right = zx + 2 * step + 7
    y_upper = zy_top - 3 * step
    y_lower = zy_top - 4 * step

    # Divider line
    div_x = 152
    d.add(Line(div_x, 10, div_x, h - 10, strokeColor=LIGHT_GRAY, strokeWidth=0.75))

    d.add(Line(px_right, y_upper, div_x - 10, y_upper + 10, strokeColor=CHARCOAL, strokeWidth=0.8))
    d.add(
        String(
            div_x - 12,
            y_upper + 14,
            "Upper",
            fontName="LibSans-Bold",
            fontSize=7.5,
            fillColor=BLACK,
            textAnchor="end",
        )
    )
    d.add(Line(px_right, y_lower, div_x - 10, y_lower - 10, strokeColor=CHARCOAL, strokeWidth=0.8))
    d.add(
        String(
            div_x - 12,
            y_lower - 18,
            "Lower",
            fontName="LibSans-Bold",
            fontSize=7.5,
            fillColor=BLACK,
            textAnchor="end",
        )
    )

    # Right panel: Upper Holdover Behavior Patterns (visual waveforms for B&W print)
    rx = div_x + 14
    wx0 = rx + 76
    w_len = 130
    tx = wx0 + w_len + 10

    d.add(
        String(
            rx,
            h - 16,
            "Upper Indicator — Holdover Light Patterns (Red)",
            fontName="LibSans-Bold",
            fontSize=8.5,
            fillColor=BLACK,
        )
    )

    # Pattern 1: Off
    y1 = h - 42
    d.add(String(rx, y1 + 2, "Off (Normal):", fontName="LibSans-Bold", fontSize=7.9, fillColor=BLACK))
    d.add(Line(wx0, y1 + 4, wx0 + w_len, y1 + 4, strokeColor=RULE_GRAY, strokeWidth=1.0, strokeDashArray=[3, 2]))
    d.add(String(tx, y1 + 2, "Dark (no holdover)", fontName="LibSans", fontSize=7.5, fillColor=DARK_GRAY))

    # Pattern 2: Slowly Breathing Red (~5 s smooth cosine with dark pause)
    y2 = h - 76
    d.add(String(rx, y2 + 4, "Breathing Red:", fontName="LibSans-Bold", fontSize=7.9, fillColor=BLACK))
    d.add(String(rx, y2 - 6, "(0–24 hours)", fontName="LibSans", fontSize=7.1, fillColor=MID_GRAY))
    d.add(Line(wx0, y2 - 3, wx0 + w_len, y2 - 3, strokeColor=LIGHT_GRAY, strokeWidth=0.6))
    wave_pts = []
    for i in range(77):
        t = i / 76.0
        cyc = (t * 2.0) % 1.0
        if 0.25 <= cyc <= 0.75:
            amp = 0.5 * (1.0 - math.cos(2.0 * math.pi * (cyc - 0.25) / 0.5))
        else:
            amp = 0.0
        wave_pts.extend([wx0 + t * w_len, y2 - 3 + amp * 16.0])
    d.add(PolyLine(wave_pts, strokeColor=BLACK, strokeWidth=1.25))
    d.add(String(tx, y2 + 4, "Gentle ~5 s fade in/out", fontName="LibSans", fontSize=7.5, fillColor=DARK_GRAY))
    d.add(String(tx, y2 - 6, "with calm dark pause", fontName="LibSans", fontSize=7.2, fillColor=MID_GRAY))

    # Pattern 3: Flashing Red (brief pulse every 2 s)
    y3 = h - 110
    d.add(String(rx, y3 + 4, "Flashing Red:", fontName="LibSans-Bold", fontSize=7.9, fillColor=BLACK))
    d.add(String(rx, y3 - 6, "(Past 24 hours)", fontName="LibSans", fontSize=7.1, fillColor=MID_GRAY))
    d.add(Line(wx0, y3 - 3, wx0 + w_len, y3 - 3, strokeColor=LIGHT_GRAY, strokeWidth=0.6))
    pulse_pts = [wx0, y3 - 3]
    for p in range(4):
        px = wx0 + 8 + p * 31
        pulse_pts.extend([px, y3 - 3, px, y3 + 13, px + 4.5, y3 + 13, px + 4.5, y3 - 3])
    pulse_pts.extend([wx0 + w_len, y3 - 3])
    d.add(PolyLine(pulse_pts, strokeColor=BLACK, strokeWidth=1.25))
    d.add(String(tx, y3 + 4, "Brief crisp flash every 2 s", fontName="LibSans", fontSize=7.5, fillColor=DARK_GRAY))
    d.add(String(tx, y3 - 6, "(holdover expired warning)", fontName="LibSans", fontSize=7.2, fillColor=MID_GRAY))

    return d


def build_daily_animations_drawing(width=CONTENT_W):
    """4-panel monochrome schematic illustrating the four daily transitions."""
    h = 92
    d = Drawing(width, h)
    gap = 10
    card_w = (width - 3 * gap) / 4.0
    card_h = h - 4

    titles = [
        ("6:00 AM — Sunrise", "Warm sun \u2192 morning blue"),
        ("12:00 PM — Noon", "Colorful radial sparks"),
        ("6:00 PM — Evening", "Falling rain \u2192 amber"),
        ("12:00 AM — Midnight", "Sweep \u2192 quiet starfield"),
    ]

    for i, (title, sub) in enumerate(titles):
        cx0 = i * (card_w + gap)
        d.add(
            Rect(
                cx0,
                2,
                card_w,
                card_h,
                rx=3,
                ry=3,
                fillColor=WHITE,
                strokeColor=RULE_GRAY,
                strokeWidth=0.75,
            )
        )
        # Mini schematic icon area: y=32..80
        mx = cx0 + card_w / 2.0
        my = 56.0
        if i == 0:
            # Sunrise: filled rising sun semicircle + horizon line + rays
            arc_pts = []
            for deg in range(0, 181, 10):
                rad = math.radians(deg)
                arc_pts.extend([mx + 14 * math.cos(rad), 40 + 14 * math.sin(rad)])
            d.add(
                Polygon(
                    arc_pts,
                    fillColor=LIGHT_GRAY,
                    strokeColor=BLACK,
                    strokeWidth=1.1,
                )
            )
            d.add(Line(cx0 + 16, 40, cx0 + card_w - 16, 40, strokeColor=CHARCOAL, strokeWidth=1.0))
            for deg in (25, 55, 90, 125, 155):
                rad = math.radians(deg)
                d.add(
                    Line(
                        mx + 17 * math.cos(rad),
                        40 + 17 * math.sin(rad),
                        mx + 23 * math.cos(rad),
                        40 + 23 * math.sin(rad),
                        strokeColor=DARK_GRAY,
                        strokeWidth=0.85,
                    )
                )
        elif i == 1:
            # Noon: radial spark burst around center
            d.add(Circle(mx, my, 3.0, fillColor=CHARCOAL, strokeColor=BLACK, strokeWidth=0.7))
            for deg in range(0, 360, 36):
                rad = math.radians(deg)
                r1 = 7 if (deg % 72 == 0) else 9
                r2 = 19 if (deg % 72 == 0) else 15
                d.add(
                    Line(
                        mx + r1 * math.cos(rad),
                        my + r1 * math.sin(rad),
                        mx + r2 * math.cos(rad),
                        my + r2 * math.sin(rad),
                        strokeColor=CHARCOAL if deg % 72 == 0 else MID_GRAY,
                        strokeWidth=1.0 if deg % 72 == 0 else 0.75,
                    )
                )
                d.add(
                    Circle(
                        mx + (r2 + 2.2) * math.cos(rad),
                        my + (r2 + 2.2) * math.sin(rad),
                        1.4,
                        fillColor=CHARCOAL,
                        strokeColor=BLACK,
                        strokeWidth=0.3,
                    )
                )
        elif i == 2:
            # Evening: falling pixel drops + horizontal sweep line
            drops = [(-26, 72), (-16, 62), (-6, 75), (4, 58), (14, 70), (24, 64), (-20, 48), (10, 46)]
            for dx, dy in drops:
                d.add(Line(mx + dx, dy + 4, mx + dx, dy, strokeColor=MID_GRAY, strokeWidth=0.7))
                d.add(Rect(mx + dx - 1.5, dy - 3, 3.0, 3.0, fillColor=CHARCOAL, strokeColor=BLACK, strokeWidth=0.4))
            d.add(Line(cx0 + 16, 40, cx0 + card_w - 16, 40, strokeColor=CHARCOAL, strokeWidth=1.1, strokeDashArray=[3, 2]))
        else:
            # Midnight: crescent moon + sparse subtle twinkling stars
            stars = [(-28, 69, 2.2), (-12, 46, 1.5), (16, 72, 2.0), (28, 52, 1.8), (6, 43, 1.3), (-22, 42, 1.4)]
            for dx, dy, sz in stars:
                d.add(Line(mx + dx - sz, dy, mx + dx + sz, dy, strokeColor=CHARCOAL, strokeWidth=0.8))
                d.add(Line(mx + dx, dy - sz, mx + dx, dy + sz, strokeColor=CHARCOAL, strokeWidth=0.8))
            d.add(Circle(mx - 2, my + 2, 10, fillColor=CHARCOAL, strokeColor=BLACK, strokeWidth=0.8))
            d.add(Circle(mx + 3, my + 4, 9, fillColor=WHITE, strokeColor=WHITE, strokeWidth=0.5))

        d.add(
            String(
                mx,
                17,
                title,
                fontName="LibSans-Bold",
                fontSize=7.5,
                fillColor=BLACK,
                textAnchor="middle",
            )
        )
        d.add(
            String(
                mx,
                7,
                sub,
                fontName="LibSans",
                fontSize=6.7,
                fillColor=MID_GRAY,
                textAnchor="middle",
            )
        )
    return d


def build_holdover_timeline_drawing(width=CONTENT_W):
    """Clean 4-stage monochrome horizontal flowchart for GPS loss & recovery."""
    h = 98
    d = Drawing(width, h)

    stages = [
        ("1. Normal GPS Lock", "Lower: Green / Amber", "Upper: Off", "GPS-qualified time"),
        ("2. Holdover (0–24 h)", "Lower: Red", "Upper: Breathing Red", "Internal estimate"),
        ("3. Expired (>24 h)", "Lower: Red", "Upper: Flashing Red", "Unverified estimate"),
        ("4. GPS Restored", "Lower: Green / Amber", "Upper: Off", "Automatic recovery"),
    ]
    n = len(stages)
    arrow_gap = 16
    box_w = (width - (n - 1) * arrow_gap) / n
    box_h = 74
    by = 12

    for i, (title, l1, l2, l3) in enumerate(stages):
        bx = i * (box_w + arrow_gap)
        bg = TINT_BG if i in (1, 2) else WHITE
        sw = 1.2 if i in (1, 2) else 0.9
        d.add(
            Rect(
                bx,
                by,
                box_w,
                box_h,
                rx=4,
                ry=4,
                fillColor=bg,
                strokeColor=CHARCOAL,
                strokeWidth=sw,
            )
        )
        d.add(
            String(
                bx + box_w / 2.0,
                by + box_h - 15,
                title,
                fontName="LibSans-Bold",
                fontSize=8.0,
                fillColor=BLACK,
                textAnchor="middle",
            )
        )
        d.add(
            Line(
                bx + 8,
                by + box_h - 21,
                bx + box_w - 8,
                by + box_h - 21,
                strokeColor=RULE_GRAY,
                strokeWidth=0.6,
            )
        )
        d.add(
            String(
                bx + box_w / 2.0,
                by + 38,
                l1,
                fontName="LibSans",
                fontSize=7.4,
                fillColor=CHARCOAL,
                textAnchor="middle",
            )
        )
        d.add(
            String(
                bx + box_w / 2.0,
                by + 26,
                l2,
                fontName="LibSans-Bold" if i in (1, 2) else "LibSans",
                fontSize=7.4,
                fillColor=BLACK,
                textAnchor="middle",
            )
        )
        d.add(
            String(
                bx + box_w / 2.0,
                by + 11,
                l3,
                fontName="LibSans-Italic",
                fontSize=7.2,
                fillColor=MID_GRAY,
                textAnchor="middle",
            )
        )

        if i < n - 1:
            ax1 = bx + box_w + 1
            ax2 = bx + box_w + arrow_gap - 2
            ay = by + box_h / 2.0
            d.add(Line(ax1, ay, ax2, ay, strokeColor=CHARCOAL, strokeWidth=1.1))
            d.add(
                Polygon(
                    [ax2, ay, ax2 - 5, ay + 3, ax2 - 5, ay - 3],
                    fillColor=CHARCOAL,
                    strokeColor=CHARCOAL,
                )
            )

    return d


def build_special_occasions_drawing(width=CONTENT_W):
    """4-panel monochrome pixel-art miniatures of the actual holiday/birthday silhouettes."""
    h = 96
    d = Drawing(width, h)

    gap = 10
    card_w = (width - 3 * gap) / 4.0
    card_h = h - 4

    def draw_mini_grid(ox, oy, cols, rows, cell, pixels_dict):
        """pixels_dict maps (x, y) -> ('solid' | 'mid' | 'light' | 'ring')."""
        for y in range(rows):
            for x in range(cols):
                px = ox + x * cell
                py = oy + (rows - 1 - y) * cell
                style = pixels_dict.get((x, y))
                if style == "solid":
                    d.add(Rect(px, py, cell - 0.8, cell - 0.8, fillColor=CHARCOAL, strokeColor=BLACK, strokeWidth=0.3))
                elif style == "mid":
                    d.add(Rect(px, py, cell - 0.8, cell - 0.8, fillColor=MID_GRAY, strokeColor=CHARCOAL, strokeWidth=0.3))
                elif style == "light":
                    d.add(Rect(px, py, cell - 0.8, cell - 0.8, fillColor=LIGHT_GRAY, strokeColor=DARK_GRAY, strokeWidth=0.3))
                elif style == "ring":
                    d.add(Rect(px, py, cell - 0.8, cell - 0.8, fillColor=WHITE, strokeColor=BLACK, strokeWidth=0.6))
                else:
                    d.add(Rect(px, py, cell - 0.8, cell - 0.8, fillColor=WHITE, strokeColor=colors.HexColor("#EAEAEA"), strokeWidth=0.2))

    # 1. Birthday Cake (exact 15x7 compact tiered silhouette from clock_birthday_theme.hpp)
    cake_px = {}
    for cx in (4, 7, 10):
        cake_px[(cx, 0)] = "ring"    # Golden flames
        cake_px[(cx, 1)] = "light"   # Cyan/mint candle sticks
    for x in range(3, 12):
        cake_px[(x, 2)] = "solid"    # Pink top frosting
        cake_px[(x, 3)] = "light"    # Gold top sponge
    for x in range(1, 14):
        cake_px[(x, 4)] = "solid"    # Pink bottom frosting
        cake_px[(x, 5)] = "light"    # Gold bottom sponge
    for x in range(0, 15):
        cake_px[(x, 6)] = "mid"      # Silver-blue platter

    # 2. American Flag (exact 17x7 silhouette from clock_holiday_theme.hpp)
    flag_px = {}
    for y in range(7):
        for x in range(17):
            if x <= 6 and y <= 3:
                is_star = ((y in (0, 2)) and x in (1, 3, 5)) or (y == 1 and x in (2, 4))
                flag_px[(x, y)] = "ring" if is_star else "solid"
            else:
                flag_px[(x, y)] = "mid" if (y % 2 == 0) else "ring"

    # 3. Halloween Pumpkin (exact 11x8 solid rounded silhouette from clock_holiday_theme.hpp)
    pump_px = {}
    for x, y in ((5, 0), (6, 0), (5, 1)):
        pump_px[(x, y)] = "solid"    # Green stalk
    for x in (2, 3, 4, 6, 7, 8):
        pump_px[(x, 1)] = "mid"
    for x in range(1, 10):
        pump_px[(x, 2)] = "mid"
        pump_px[(x, 6)] = "mid"
    for y in (3, 4, 5):
        for x in range(0, 11):
            pump_px[(x, y)] = "mid"
    for x in range(2, 9):
        pump_px[(x, 7)] = "mid"

    # 4. Christmas Tree (5x7) + Snowflake (5x5) side by side (13x7 canvas)
    xmas_px = {}
    xmas_px[(2, 0)] = "ring"         # Gold star
    xmas_px[(2, 1)] = "solid"
    for x in (1, 2, 3):
        xmas_px[(x, 2)] = "solid"
    for y in (3, 4, 5):
        for x in range(5):
            xmas_px[(x, y)] = "solid"
    xmas_px[(2, 6)] = "mid"          # Brown trunk
    # Snowflake at cols 8..12, rows 1..5
    for x, y in ((10, 1), (10, 2), (8, 3), (9, 3), (10, 3), (11, 3), (12, 3), (10, 4), (10, 5)):
        xmas_px[(x, y)] = "ring"
    for x, y in ((8, 1), (12, 1), (9, 2), (11, 2), (9, 4), (11, 4), (8, 5), (12, 5)):
        xmas_px[(x, y)] = "light"

    panels = [
        ("Birthday Cake", "Pink, gold, cyan, flames", 15, 7, 5.4, cake_px),
        ("Independence Day", "Blue canton, red/white", 17, 7, 5.0, flag_px),
        ("Halloween Pumpkin", "Solid orange, green stalk", 11, 8, 5.4, pump_px),
        ("Christmas Scene", "Green tree, icy snowflake", 13, 7, 5.4, xmas_px),
    ]

    for i, (title, colors_txt, cols, rows, cell, pxmap) in enumerate(panels):
        cx0 = i * (card_w + gap)
        d.add(
            Rect(
                cx0,
                2,
                card_w,
                card_h,
                rx=3,
                ry=3,
                fillColor=WHITE,
                strokeColor=RULE_GRAY,
                strokeWidth=0.75,
            )
        )
        gw = cols * cell
        gh = rows * cell
        gx = cx0 + (card_w - gw) / 2.0
        gy = 30 + (card_h - 32 - gh) / 2.0
        draw_mini_grid(gx, gy, cols, rows, cell, pxmap)
        d.add(
            String(
                cx0 + card_w / 2.0,
                17,
                title,
                fontName="LibSans-Bold",
                fontSize=7.8,
                fillColor=BLACK,
                textAnchor="middle",
            )
        )
        d.add(
            String(
                cx0 + card_w / 2.0,
                7,
                colors_txt,
                fontName="LibSans",
                fontSize=6.8,
                fillColor=MID_GRAY,
                textAnchor="middle",
            )
        )

    return d


# ---------------------------------------------------------------------------
# Typography & reusable flowables
# ---------------------------------------------------------------------------
def make_styles():
    return {
        "eyebrow": ParagraphStyle(
            "eyebrow",
            fontName="LibSans-Bold",
            fontSize=9,
            leading=12,
            textColor=MID_GRAY,
            alignment=TA_CENTER,
            spaceAfter=10,
        ),
        "cover_title": ParagraphStyle(
            "cover_title",
            fontName="LibSans-Bold",
            fontSize=27,
            leading=32,
            textColor=BLACK,
            alignment=TA_CENTER,
            spaceAfter=6,
        ),
        "cover_edition": ParagraphStyle(
            "cover_edition",
            fontName="LibSans",
            fontSize=15,
            leading=20,
            textColor=DARK_GRAY,
            alignment=TA_CENTER,
            spaceAfter=14,
        ),
        "cover_doc": ParagraphStyle(
            "cover_doc",
            fontName="LibSans-Bold",
            fontSize=13,
            leading=18,
            textColor=CHARCOAL,
            alignment=TA_CENTER,
            spaceAfter=6,
        ),
        "cover_sub": ParagraphStyle(
            "cover_sub",
            fontName="LibSans",
            fontSize=10,
            leading=14,
            textColor=MID_GRAY,
            alignment=TA_CENTER,
        ),
        "h1": ParagraphStyle(
            "h1",
            fontName="LibSans-Bold",
            fontSize=15,
            leading=19,
            textColor=BLACK,
            spaceBefore=4,
            spaceAfter=6,
            keepWithNext=True,
        ),
        "h2": ParagraphStyle(
            "h2",
            fontName="LibSans-Bold",
            fontSize=11,
            leading=14,
            textColor=CHARCOAL,
            spaceBefore=10,
            spaceAfter=4,
            keepWithNext=True,
        ),
        "body": ParagraphStyle(
            "body",
            fontName="LibSans",
            fontSize=9.6,
            leading=13.8,
            textColor=CHARCOAL,
            spaceAfter=6,
        ),
        "body_tight": ParagraphStyle(
            "body_tight",
            fontName="LibSans",
            fontSize=9.3,
            leading=13.0,
            textColor=CHARCOAL,
            spaceAfter=4,
        ),
        "bullet": ParagraphStyle(
            "bullet",
            fontName="LibSans",
            fontSize=9.4,
            leading=13.4,
            leftIndent=14,
            firstLineIndent=-9,
            textColor=CHARCOAL,
            spaceAfter=3.5,
        ),
        "step_body": ParagraphStyle(
            "step_body",
            fontName="LibSans",
            fontSize=9.3,
            leading=13.0,
            textColor=CHARCOAL,
            spaceAfter=2,
        ),
        "th": ParagraphStyle(
            "th",
            fontName="LibSans-Bold",
            fontSize=8.6,
            leading=11.4,
            textColor=BLACK,
        ),
        "td": ParagraphStyle(
            "td",
            fontName="LibSans",
            fontSize=8.5,
            leading=11.5,
            textColor=CHARCOAL,
        ),
        "td_bold": ParagraphStyle(
            "td_bold",
            fontName="LibSans-Bold",
            fontSize=8.5,
            leading=11.5,
            textColor=BLACK,
        ),
        "td_compact": ParagraphStyle(
            "td_compact",
            fontName="LibSans",
            fontSize=8.2,
            leading=10.6,
            textColor=CHARCOAL,
        ),
        "td_bold_compact": ParagraphStyle(
            "td_bold_compact",
            fontName="LibSans-Bold",
            fontSize=8.2,
            leading=10.6,
            textColor=BLACK,
        ),
        "bullet_tight": ParagraphStyle(
            "bullet_tight",
            fontName="LibSans",
            fontSize=8.9,
            leading=12.0,
            leftIndent=14,
            firstLineIndent=-9,
            textColor=CHARCOAL,
            spaceAfter=2.2,
        ),
        "box_title": ParagraphStyle(
            "box_title",
            fontName="LibSans-Bold",
            fontSize=9.2,
            leading=12.5,
            textColor=BLACK,
            spaceAfter=3,
        ),
        "box_body": ParagraphStyle(
            "box_body",
            fontName="LibSans",
            fontSize=8.9,
            leading=12.6,
            textColor=CHARCOAL,
        ),
        "colophon": ParagraphStyle(
            "colophon",
            fontName="LibSans",
            fontSize=8.5,
            leading=12,
            textColor=MID_GRAY,
            alignment=TA_CENTER,
        ),
    }


def section_header(title, st):
    """Heading with crisp thin bottom rule (classic consumer manual style)."""
    tbl = Table(
        [[Paragraph(title, st["h1"])]],
        colWidths=[CONTENT_W],
    )
    tbl.setStyle(
        TableStyle(
            [
                ("LEFTPADDING", (0, 0), (-1, -1), 0),
                ("RIGHTPADDING", (0, 0), (-1, -1), 0),
                ("TOPPADDING", (0, 0), (-1, -1), 0),
                ("BOTTOMPADDING", (0, 0), (-1, -1), 3),
                ("LINEBELOW", (0, 0), (-1, -1), 1.0, CHARCOAL),
            ]
        )
    )
    return tbl


def callout_box(title, body, st, accent=False):
    """Low-ink monochrome bordered callout box."""
    content = [
        Paragraph(title, st["box_title"]),
        Paragraph(body, st["box_body"]),
    ]
    tbl = Table([[content]], colWidths=[CONTENT_W])
    tbl.setStyle(
        TableStyle(
            [
                ("BACKGROUND", (0, 0), (-1, -1), TINT_BG),
                ("BOX", (0, 0), (-1, -1), 0.85, CHARCOAL),
                ("LINEBEFORE", (0, 0), (0, -1), 3.0 if accent else 1.8, BLACK),
                ("LEFTPADDING", (0, 0), (-1, -1), 11),
                ("RIGHTPADDING", (0, 0), (-1, -1), 11),
                ("TOPPADDING", (0, 0), (-1, -1), 7),
                ("BOTTOMPADDING", (0, 0), (-1, -1), 7),
            ]
        )
    )
    return tbl


def styled_table(headers, rows, col_widths, st, bold_col0=True, pad_v=4.5, compact=False):
    th_style = st["th"]
    td_style = st["td_compact"] if compact else st["td"]
    td_bold = st["td_bold_compact"] if compact else st["td_bold"]
    data = [[Paragraph(h, th_style) for h in headers]]
    for row in rows:
        cells = []
        for idx, val in enumerate(row):
            style = td_bold if (bold_col0 and idx == 0) else td_style
            cells.append(Paragraph(val, style))
        data.append(cells)
    tbl = Table(data, colWidths=col_widths, repeatRows=1)
    tbl.setStyle(
        TableStyle(
            [
                ("BACKGROUND", (0, 0), (-1, 0), TINT_BG),
                ("LINEABOVE", (0, 0), (-1, 0), 1.0, CHARCOAL),
                ("LINEBELOW", (0, 0), (-1, 0), 0.9, CHARCOAL),
                ("LINEBELOW", (0, 1), (-1, -2), 0.45, RULE_GRAY),
                ("LINEBELOW", (0, -1), (-1, -1), 0.9, CHARCOAL),
                ("VALIGN", (0, 0), (-1, -1), "TOP"),
                ("LEFTPADDING", (0, 0), (-1, -1), 6),
                ("RIGHTPADDING", (0, 0), (-1, -1), 6),
                ("TOPPADDING", (0, 0), (-1, -1), pad_v),
                ("BOTTOMPADDING", (0, 0), (-1, -1), pad_v),
            ]
        )
    )
    return tbl


# ---------------------------------------------------------------------------
# Page Chrome (Cover vs Interior)
# ---------------------------------------------------------------------------
def draw_cover_chrome(canvas, doc):
    canvas.saveState()
    # Subtle top and bottom architectural hairline rules on cover
    canvas.setStrokeColor(CHARCOAL)
    canvas.setLineWidth(1.2)
    canvas.line(MARGIN_X, PAGE_H - 0.65 * inch, PAGE_W - MARGIN_X, PAGE_H - 0.65 * inch)
    canvas.setStrokeColor(RULE_GRAY)
    canvas.setLineWidth(0.75)
    canvas.line(MARGIN_X, 0.95 * inch, PAGE_W - MARGIN_X, 0.95 * inch)
    canvas.restoreState()


def draw_interior_chrome(canvas, doc):
    canvas.saveState()
    # Running Header
    header_y = PAGE_H - 0.52 * inch
    canvas.setFont("LibSans", 8)
    canvas.setFillColor(MID_GRAY)
    canvas.drawString(MARGIN_X, header_y, "Absurdly Accurate Clock — Consumer Edition")
    canvas.drawRightString(PAGE_W - MARGIN_X, header_y, "Owner's Manual")
    canvas.setStrokeColor(LIGHT_GRAY)
    canvas.setLineWidth(0.6)
    canvas.line(MARGIN_X, header_y - 4, PAGE_W - MARGIN_X, header_y - 4)

    # Running Footer
    footer_y = 0.46 * inch
    canvas.setStrokeColor(LIGHT_GRAY)
    canvas.setLineWidth(0.6)
    canvas.line(MARGIN_X, footer_y + 11, PAGE_W - MARGIN_X, footer_y + 11)
    canvas.setFont("LibSans", 8)
    canvas.setFillColor(MID_GRAY)
    canvas.drawString(MARGIN_X, footer_y, "Firmware v1.0.0  •  DIM8 Labs")
    canvas.setFont("LibSans-Bold", 8)
    canvas.setFillColor(CHARCOAL)
    canvas.drawRightString(PAGE_W - MARGIN_X, footer_y, f"Page {doc.page}")
    canvas.restoreState()


# ---------------------------------------------------------------------------
# Document Assembly
# ---------------------------------------------------------------------------
def build():
    register_fonts()
    ASSETS_DIR.mkdir(parents=True, exist_ok=True)
    with CONTENT_PATH.open("r", encoding="utf-8") as fh:
        content = json.load(fh)

    st = make_styles()

    # Build vector drawings once & export standalone SVGs for reproducibility
    cover_svg = build_cover_display_drawing()
    setup_svg = build_setup_drawing()
    display_svg = build_display_layout_drawing()
    status_svg = build_status_indicators_drawing()
    timeline_svg = build_holdover_timeline_drawing()
    daily_svg = build_daily_animations_drawing()
    occasions_svg = build_special_occasions_drawing()

    svg_exports = {
        "cover_display.svg": cover_svg,
        "setup_diagram.svg": setup_svg,
        "display_layout.svg": display_svg,
        "status_indicators.svg": status_svg,
        "holdover_timeline.svg": timeline_svg,
        "daily_animations.svg": daily_svg,
        "special_occasions.svg": occasions_svg,
    }
    for fname, drawing in svg_exports.items():
        renderSVG.drawToFile(drawing, str(ASSETS_DIR / fname))

    doc = BaseDocTemplate(
        str(PDF_PATH),
        pagesize=letter,
        leftMargin=MARGIN_X,
        rightMargin=MARGIN_X,
        topMargin=MARGIN_TOP,
        bottomMargin=MARGIN_BOT,
        title=content["meta"]["title"],
        author=content["meta"]["attribution"],
        subject="Consumer Owner's Manual — Firmware v1.0.0",
    )

    frame_cover = Frame(
        MARGIN_X, 1.0 * inch, CONTENT_W, PAGE_H - 1.75 * inch,
        leftPadding=0, rightPadding=0, topPadding=0, bottomPadding=0, id="cover_frame"
    )
    frame_body = Frame(
        MARGIN_X, MARGIN_BOT, CONTENT_W, PAGE_H - MARGIN_TOP - MARGIN_BOT,
        leftPadding=0, rightPadding=0, topPadding=0, bottomPadding=0, id="body_frame"
    )

    doc.addPageTemplates(
        [
            PageTemplate(id="Cover", frames=[frame_cover], onPage=draw_cover_chrome),
            PageTemplate(id="Interior", frames=[frame_body], onPage=draw_interior_chrome),
        ]
    )

    story = []

    # =======================================================================
    # PAGE 1: COVER
    # =======================================================================
    meta = content["meta"]
    story.append(Spacer(1, 0.55 * inch))
    story.append(Paragraph("DIMENSION EIGHT LABS", st["eyebrow"]))
    story.append(Spacer(1, 0.25 * inch))
    story.append(Paragraph(meta["product_title"], st["cover_title"]))
    story.append(Paragraph(meta["edition"], st["cover_edition"]))

    # Crisp centered rule
    rule_tbl = Table([[""]], colWidths=[1.6 * inch])
    rule_tbl.setStyle(TableStyle([("LINEABOVE", (0, 0), (-1, -1), 1.4, CHARCOAL)]))
    story.append(rule_tbl)
    story.append(Spacer(1, 0.16 * inch))
    story.append(Paragraph(meta["document_type"], st["cover_doc"]))
    story.append(Spacer(1, 0.52 * inch))

    story.append(cover_svg)

    story.append(Spacer(1, 0.72 * inch))
    story.append(
        Paragraph(
            "GPS-Synchronized Household Timepiece  •  U.S. Eastern Time (Automatic DST)",
            st["cover_sub"],
        )
    )
    story.append(Spacer(1, 0.10 * inch))
    story.append(
        Paragraph(
            f"{meta['firmware_label']}  •  Designed and built by {meta['attribution']}",
            st["cover_sub"],
        )
    )
    story.append(NextPageTemplate("Interior"))
    story.append(PageBreak())

    # =======================================================================
    # PAGE 2: 1. WELCOME & 2. GETTING STARTED
    # =======================================================================
    wel = content["welcome"]
    story.append(section_header(wel["heading"], st))
    story.append(Spacer(1, 4))
    for p in wel["paragraphs"]:
        story.append(Paragraph(p, st["body_tight"]))
    for h_item in wel["highlights"]:
        story.append(Paragraph(f"•  {h_item}", st["bullet_tight"]))

    story.append(Spacer(1, 6))
    gs = content["getting_started"]
    story.append(section_header(gs["heading"], st))
    story.append(Spacer(1, 4))
    story.append(Paragraph(gs["intro"], st["body_tight"]))
    story.append(setup_svg)
    story.append(Spacer(1, 4))

    step_rows = []
    for idx, step in enumerate(gs["steps"], start=1):
        badge = Paragraph(f"<b>{idx}</b>", ParagraphStyle("badge", fontName="LibSans-Bold", fontSize=9.0, alignment=TA_CENTER, textColor=BLACK))
        text_cell = Paragraph(f"<b>{step['title']}.</b>  {step['body']}", st["td_compact"])
        step_rows.append([badge, text_cell])
    steps_tbl = Table(step_rows, colWidths=[0.30 * inch, CONTENT_W - 0.30 * inch])
    steps_tbl.setStyle(
        TableStyle(
            [
                ("VALIGN", (0, 0), (-1, -1), "TOP"),
                ("BACKGROUND", (0, 0), (0, -1), TINT_BG),
                ("BOX", (0, 0), (0, -1), 0.5, RULE_GRAY),
                ("LINEBELOW", (0, 0), (-1, -2), 0.4, LIGHT_GRAY),
                ("LEFTPADDING", (0, 0), (0, -1), 3),
                ("RIGHTPADDING", (0, 0), (0, -1), 3),
                ("LEFTPADDING", (1, 0), (1, -1), 8),
                ("RIGHTPADDING", (1, 0), (1, -1), 2),
                ("TOPPADDING", (0, 0), (-1, -1), 3),
                ("BOTTOMPADDING", (0, 0), (-1, -1), 3),
            ]
        )
    )
    story.append(steps_tbl)
    story.append(Spacer(1, 6))
    story.append(callout_box(gs["note_title"], gs["note_body"], st))
    story.append(PageBreak())

    # =======================================================================
    # PAGE 3: 3. UNDERSTANDING THE DISPLAY
    # =======================================================================
    disp = content["display"]
    story.append(section_header(disp["heading"], st))
    story.append(Spacer(1, 6))
    story.append(Paragraph(disp["intro"], st["body"]))
    story.append(Spacer(1, 6))
    story.append(display_svg)
    story.append(Spacer(1, 10))

    disp_rows = [[el["name"], el["detail"]] for el in disp["elements"]]
    story.append(
        styled_table(
            ["Display Element", "Purpose & Behavior"],
            disp_rows,
            [1.95 * inch, CONTENT_W - 1.95 * inch],
            st,
        )
    )
    story.append(Spacer(1, 10))
    story.append(
        callout_box(
            "Always-Visible Informational Layer",
            disp["overlay_note"],
            st,
        )
    )
    story.append(PageBreak())

    # =======================================================================
    # PAGE 4: 4. STATUS INDICATORS
    # =======================================================================
    si = content["status_indicators"]
    story.append(section_header(si["heading"], st))
    story.append(Spacer(1, 5))
    story.append(Paragraph(si["intro"], st["body_tight"]))
    story.append(Spacer(1, 4))
    story.append(status_svg)
    story.append(Spacer(1, 6))

    story.append(Paragraph(si["gps_heading"], st["h2"]))
    story.append(
        styled_table(
            ["Color", "Condition", "What It Means"],
            si["gps_rows"],
            [0.85 * inch, 1.85 * inch, CONTENT_W - 2.70 * inch],
            st,
        )
    )

    story.append(Paragraph(si["holdover_heading"], st["h2"]))
    story.append(
        styled_table(
            ["Indication", "Condition", "What It Means"],
            si["holdover_rows"],
            [1.15 * inch, 1.65 * inch, CONTENT_W - 2.80 * inch],
            st,
        )
    )

    story.append(Spacer(1, 10))
    story.append(callout_box(si["callout_title"], si["callout_body"], st, accent=True))
    story.append(PageBreak())

    # =======================================================================
    # PAGE 5: INDICATOR COMBINATIONS & 5. WHAT HAPPENS WHEN GPS IS LOST?
    # =======================================================================
    story.append(Paragraph(si["combos_heading"], st["h2"]))
    story.append(
        styled_table(
            ["Upper (Holdover)", "Lower (GPS)", "Clock State"],
            si["combos_rows"],
            [1.30 * inch, 0.85 * inch, CONTENT_W - 2.15 * inch],
            st,
            pad_v=3.8,
            compact=True,
        )
    )

    story.append(Spacer(1, 12))
    gl = content["gps_loss"]
    story.append(section_header(gl["heading"], st))
    story.append(Spacer(1, 5))
    story.append(Paragraph(gl["intro"], st["body_tight"]))
    story.append(Spacer(1, 4))
    story.append(timeline_svg)
    story.append(Spacer(1, 7))

    for para in gl["paragraphs"]:
        head, sep, rest = para.partition(":")
        if sep:
            story.append(Paragraph(f"<b>{head}:</b>{rest}", st["body_tight"]))
        else:
            story.append(Paragraph(para, st["body_tight"]))

    story.append(Spacer(1, 6))
    story.append(callout_box(gl["power_box_title"], gl["power_box_body"], st, accent=True))
    story.append(PageBreak())

    # =======================================================================
    # PAGE 6: 6. DAILY ANIMATIONS
    # =======================================================================
    da = content["daily_animations"]
    story.append(section_header(da["heading"], st))
    story.append(Spacer(1, 6))
    story.append(Paragraph(da["intro"], st["body"]))
    story.append(Spacer(1, 4))
    story.append(daily_svg)
    story.append(Spacer(1, 10))

    oh_head, oh_sep, oh_rest = da["ordinary_hour"].partition(":")
    story.append(Paragraph(f"<b>{oh_head}:</b>{oh_rest}", st["body"]))
    story.append(Spacer(1, 4))

    da_rows = [
        [m["time"], m["colors"], m["description"]] for m in da["moments"]
    ]
    story.append(
        styled_table(
            ["Daily Moment", "Display Colors", "What You Will See"],
            da_rows,
            [1.22 * inch, 1.38 * inch, CONTENT_W - 2.60 * inch],
            st,
            pad_v=6.0,
        )
    )
    story.append(Spacer(1, 12))
    story.append(
        callout_box(
            "Quiet Between Transitions",
            "Every daily animation is brief and self-completing. Between transitions, the display returns smoothly to steady, non-flickering warm-white numerals centered on the panel.",
            st,
        )
    )
    story.append(PageBreak())

    # =======================================================================
    # PAGE 7: 7. SPECIAL OCCASIONS
    # =======================================================================
    so = content["special_occasions"]
    story.append(section_header(so["heading"], st))
    story.append(Spacer(1, 6))
    story.append(Paragraph(so["intro"], st["body"]))
    story.append(Spacer(1, 4))
    story.append(occasions_svg)
    story.append(Spacer(1, 10))

    so_rows = [
        [f"{o['name']}<br/><font size='7.5' color='#555555'>{o['when']}</font>",
         o["colors"],
         o["description"]]
        for o in so["occasions"]
    ]
    story.append(
        styled_table(
            ["Occasion", "Display Colors", "What You Will See"],
            so_rows,
            [1.30 * inch, 1.25 * inch, CONTENT_W - 2.55 * inch],
            st,
            pad_v=5.5,
        )
    )
    story.append(Spacer(1, 10))
    story.append(callout_box(so["note_title"], so["note_body"], st))
    story.append(PageBreak())

    # =======================================================================
    # PAGE 8: 8. EVERYDAY OPERATION & CARE + 9. TROUBLESHOOTING
    # =======================================================================
    care = content["care"]
    story.append(section_header(care["heading"], st))
    story.append(Spacer(1, 4))
    story.append(Paragraph(care["intro"], st["body_tight"]))
    for item in care["items"]:
        story.append(
            Paragraph(f"•  <b>{item['title']}:</b> {item['body']}", st["bullet_tight"])
        )

    story.append(Spacer(1, 6))
    tr = content["troubleshooting"]
    story.append(section_header(tr["heading"], st))
    story.append(Spacer(1, 4))
    story.append(Paragraph(tr["intro"], st["body_tight"]))
    story.append(Spacer(1, 1))
    story.append(
        styled_table(
            ["Symptom", "Likely Cause", "What To Do"],
            tr["rows"],
            [1.56 * inch, 1.66 * inch, CONTENT_W - 3.22 * inch],
            st,
            pad_v=3.0,
            compact=True,
        )
    )
    story.append(Spacer(1, 5))
    story.append(callout_box("Service & Assistance", tr["support_note"], st))
    story.append(PageBreak())

    # =======================================================================
    # PAGE 9: 10. SPECIFICATIONS & QUICK REFERENCE
    # =======================================================================
    spec = content["specifications"]
    story.append(section_header(spec["heading"], st))
    story.append(Spacer(1, 6))
    story.append(
        styled_table(
            ["Specification", "Details"],
            spec["rows"],
            [1.80 * inch, CONTENT_W - 1.80 * inch],
            st,
        )
    )

    story.append(Spacer(1, 16))
    qr_title = Paragraph("At-a-Glance Owner's Quick Reference", st["h2"])
    qr_rows = [
        ["Normal Display", "Warm-white 12-hour Eastern time; blue day-of-month dot along bottom row (days 1–31 left to right)."],
        ["Lower Right Dot", "GPS Health — Green: 5+ satellites (qualified)  |  Amber: 4 satellites (qualified)  |  Red: Not qualified."],
        ["Upper Right Dot", "Holdover — Off: Normal  |  Slowly Breathing Red: Holdover (0–24 h)  |  Flashing Red: Past 24 h (unverified)."],
        ["Power & Antenna", "Supplied 12 V DC adapter only; place external GPS antenna near a window with clear sky view."],
        ["Power Outage", "Holdover does not survive power loss; clock restarts blank and reacquires GPS automatically."],
        ["Cleaning", "Disconnect power before gently wiping the display lens with a soft, lint-free cloth."],
    ]
    qr_tbl = styled_table(
        ["Topic", "Summary"],
        qr_rows,
        [1.45 * inch, CONTENT_W - 1.45 * inch],
        st,
    )
    story.append(KeepTogether([qr_title, Spacer(1, 3), qr_tbl]))

    story.append(Spacer(1, 24))
    colophon_rule = Table([[""]], colWidths=[2.4 * inch])
    colophon_rule.setStyle(TableStyle([("LINEABOVE", (0, 0), (-1, -1), 0.75, RULE_GRAY)]))
    story.append(colophon_rule)
    story.append(Spacer(1, 6))
    story.append(Paragraph(spec["colophon"], st["colophon"]))

    doc.build(story)
    print(f"Generated PDF: {PDF_PATH}")
    print(f"Generated {len(svg_exports)} SVG assets in: {ASSETS_DIR}")


if __name__ == "__main__":
    build()
