# AAC-CE Consumer Owner's Manual (`v1.0.0`)

This directory contains the print-ready consumer Owner's Manual and its editable, reproducible source files.

## Files

- `AAC-CE-Owners-Manual-v1.0.pdf` — Print-ready US Letter (8.5 × 11 in) Owner's Manual optimized for monochrome laser printing.
- `manual_content.json` — Editable structured text source for all manual sections, tables, and callouts.
- `build_manual.py` — Deterministic Python/ReportLab generator that builds the PDF and regenerates all standalone SVG vector diagrams.
- `assets/` — Standalone vector SVG diagrams generated alongside the PDF:
  - `cover_display.svg`
  - `setup_diagram.svg`
  - `display_layout.svg`
  - `status_indicators.svg`
  - `holdover_timeline.svg`
  - `daily_animations.svg`
  - `special_occasions.svg`

## Regenerating the Manual

Requires Python 3 with `reportlab` and the standard `Liberation Sans` system font:

```sh
python3 docs/owners-manual/build_manual.py
```

To verify page count and US Letter dimensions:

```sh
pdfinfo docs/owners-manual/AAC-CE-Owners-Manual-v1.0.pdf
```
