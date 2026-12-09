# PCB and enclosure design files

This directory contains the KiCad project and the SolidCraft enclosure source.
Both are exported automatically by the release workflow.

## Sources

- `pcbdesign/OpenP1Bridge/` — KiCad 10 project, schematic, PCB, local symbols,
  footprints and 3D models.
- `design/OpenP1Bridge.sc` — SolidCraft enclosure/assembly design.
- `design/OpenP1Bridge_Enclosure.3mf` — printable enclosure model.

## Release exports

Each tagged release publishes:

| Asset | Contents |
| --- | --- |
| `*-pcb-manufacturing.zip` | Gerbers, PTH/NPTH drill files, drill maps, BOM, component positions and schematic PDF |
| `*-pcb-board.step` | PCB outline with no component models |
| `*-pcb-assembly.step` | PCB with component 3D models |
| `*-pcb-schematic.pdf` | Schematic PDF |
| `*-pcb-bom.csv` | Bill of materials |
| `*-pcb-positions.csv` | Component placement positions |
| `*-assembly.step` | SolidCraft full assembly STEP export |
| `*-enclosure.3mf` | Printable enclosure 3MF |
| `*-hardware-source.zip` | KiCad and SolidCraft source files |

The manufacturing zip is also validated with `unzip -t` before publishing.
DRC/ERC reports are generated as non-blocking CI artifacts until the board is
clean; they are not part of the public release.

## Local export

Use KiCad 10. The release workflow uses the official full image because it
contains the KiCad 3D model libraries:

```sh
docker pull kicad/kicad:10.0.8-full

mkdir -p /tmp/openp1bridge-hardware/gerbers
chmod -R 777 /tmp/openp1bridge-hardware

docker run --rm \
  -v "$PWD/pcbdesign:/work:ro" \
  -v /tmp/openp1bridge-hardware:/out \
  -w /work/OpenP1Bridge \
  kicad/kicad:10.0.8-full bash -lc '
    kicad-cli pcb export gerbers -o /out/gerbers \
      --layers F.Cu,B.Cu,F.Mask,B.Mask,F.Silkscreen,B.Silkscreen,F.Paste,B.Paste,Edge.Cuts \
      --board-plot-params OpenP1Bridge.kicad_pcb
    kicad-cli pcb export drill -o /out/gerbers \
      --format excellon --excellon-separate-th \
      --generate-map --map-format gerberx2 \
      --generate-report --report-path /out/gerbers/drill-report.txt \
      OpenP1Bridge.kicad_pcb
    kicad-cli pcb export step --board-only \
      -o /out/OpenP1Bridge-board.step OpenP1Bridge.kicad_pcb
    kicad-cli pcb export step --subst-models \
      -o /out/OpenP1Bridge-assembly.step OpenP1Bridge.kicad_pcb
    kicad-cli pcb export pos --format csv --units mm --side both \
      -o /out/OpenP1Bridge-positions.csv OpenP1Bridge.kicad_pcb
    kicad-cli sch export bom -o /out/OpenP1Bridge-bom.csv OpenP1Bridge.kicad_sch
    kicad-cli sch export pdf -o /out/OpenP1Bridge-schematic.pdf OpenP1Bridge.kicad_sch
  '
```

The SolidCraft CLI is distributed with the SolidCraft releases. For example:

```sh
curl -fL -o /tmp/solidcraft-cli.tar.gz \
  https://github.com/tangency-labs/solidcraft/releases/download/v0.59.0/solidcraft-cli-0.59.0-linux-x86_64.tar.gz
mkdir -p /tmp/solidcraft-cli
tar -xzf /tmp/solidcraft-cli.tar.gz -C /tmp/solidcraft-cli --strip-components=1
chmod +x /tmp/solidcraft-cli/solidcraft-cli

/tmp/solidcraft-cli/solidcraft-cli run design/OpenP1Bridge.sc \
  --out /tmp/openp1bridge-hardware/OpenP1Bridge-assembly.step
cp design/OpenP1Bridge_Enclosure.3mf \
  /tmp/openp1bridge-hardware/OpenP1Bridge-enclosure.3mf
```

## Known limitation

The board references the standard KiCad model
`LED_WS2812B-2020_PLCC4_2.0x2.0mm.step`, which is not present in KiCad 10's
library. The STEP export still completes, but logs a missing-model warning for
that component. Add the vendor STEP model to
`libs/OpenP1Bridge.3dshapes/` and point the footprint at it to remove the
warning.
