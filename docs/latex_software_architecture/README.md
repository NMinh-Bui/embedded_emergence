# Six-Motor Firmware Software Architecture (LaTeX project)

This English document describes the `embedded_stm32` firmware as inspected on
1 December 2026. It covers the project-owned functions, control flow, timing,
configuration, serial commands, fault behavior, and known limits. The companion
wiring/flash guide is a separate LaTeX project.

## Files

- `main.tex` - editable LaTeX source.
- [Published PDF](../SOFTWARE_ARCHITECTURE_EN.pdf).
- `source_sha256.txt` - hashes of the project source files used for this review.

## Rebuild

From this directory, run `pdflatex -interaction=nonstopmode -halt-on-error main.tex`
twice. A working LaTeX installation needs the standard packages named in
`main.tex`, including TikZ and `needspace`.

The firmware source is in `../../Core` and `../../Drivers`.
