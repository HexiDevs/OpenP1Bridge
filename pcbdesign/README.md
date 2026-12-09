# PCB and enclosure design files

This directory contains the KiCad project and the SolidCraft enclosure source.
Both are exported automatically by the release workflow.

## Sources

- `pcbdesign/OpenP1Bridge/` — KiCad 10 project, schematic, PCB, local symbols,
  footprints and 3D models.
- `design/OpenP1Bridge.sc` — SolidCraft enclosure design (base + cap).

## Release exports

Each tagged release publishes only the essential hardware files:

| Asset | Contents |
| --- | --- |
| `*-pcb-jlcpcb.zip` | Gerbers, PTH/NPTH drill files and drill maps, ready for the JLCPCB PCB order |
| `*-pcb.step` | KiCad board with component 3D models |
| `*-enclosure.step` | SolidCraft enclosure assembly (base + cap) |
| `*-enclosure-base.3mf` | Printable enclosure base |
| `*-enclosure-cap.3mf` | Printable enclosure cap |

The JLCPCB zip is validated with `unzip -t` before publishing. DRC/ERC reports
are generated as non-blocking CI artifacts until the board is clean; they are
not part of the public release.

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
    kicad-cli pcb export step --subst-models \
      -o /out/OpenP1Bridge-pcb.step OpenP1Bridge.kicad_pcb
  '

cd /tmp/openp1bridge-hardware
( cd gerbers && zip -r ../OpenP1Bridge-jlcpcb.zip . )
```

The SolidCraft CLI is distributed with the SolidCraft releases. The release
workflow runs a small command script so the enclosure STEP and the two print
files are exported from the same `.sc` design:

```sh
curl -fL -o /tmp/solidcraft-cli.tar.gz \
  https://github.com/tangency-labs/solidcraft/releases/download/v0.59.0/solidcraft-cli-0.59.0-linux-x86_64.tar.gz
mkdir -p /tmp/solidcraft-cli
tar -xzf /tmp/solidcraft-cli.tar.gz -C /tmp/solidcraft-cli --strip-components=1
chmod +x /tmp/solidcraft-cli/solidcraft-cli

cat > /tmp/solidcraft-export.json <<'EOF'
{"commands":[
  {"command":"file.export_step","params":{"path":"/tmp/openp1bridge-hardware/OpenP1Bridge-enclosure.step","bodies":["Body1","Cap"]}},
  {"command":"file.export_3mf","params":{"path":"/tmp/openp1bridge-hardware/OpenP1Bridge-enclosure-base.3mf","bodies":["Body1"],"quality":"fine"}},
  {"command":"file.export_3mf","params":{"path":"/tmp/openp1bridge-hardware/OpenP1Bridge-enclosure-cap.3mf","bodies":["Cap"],"quality":"fine"}}
]}
EOF

/tmp/solidcraft-cli/solidcraft-cli run /tmp/solidcraft-export.json \
  --in design/OpenP1Bridge.sc
```

## Known limitation

The board references the standard KiCad model
`LED_WS2812B-2020_PLCC4_2.0x2.0mm.step`, which is not present in KiCad 10's
library. The STEP export still completes, but logs a missing-model warning for
that component. Add the vendor STEP model to
`libs/OpenP1Bridge.3dshapes/` and point the footprint at it to remove the
warning.
