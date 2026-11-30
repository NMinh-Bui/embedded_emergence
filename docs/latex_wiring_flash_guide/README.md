# NUCLEO-F446RE Wiring and Flash Guide (LaTeX project)

This English guide documents the current direct-wiring revision for one
NUCLEO-F446RE, three DRI0041 drivers, six FIT0185 motors, external 12 V motor
power, external 5 V encoder power, and USB-powered Nucleo. It includes the
68-wire physical list and three wiring sheets.

## Files

- `main.tex` - editable LaTeX source.
- `wires.tex` - LaTeX appendix table generated from the 68-wire CSV.
- `wiring_68_wires_en.csv` - source wire list.
- `images/driver_1_wiring.png`, `driver_2_wiring.png`, `driver_3_wiring.png` - diagram sheets.
- [Published PDF](../WIRING_AND_FLASH_GUIDE_EN.pdf).
- `source_sha256.txt` - hashes of the source wiring data and firmware mapping.

## Rebuild

From this directory, run `pdflatex -interaction=nonstopmode -halt-on-error main.tex`
twice. Keep `wires.tex` and the `images/` directory beside `main.tex`.

The firmware source is in `../../Core` and `../../Drivers`.
