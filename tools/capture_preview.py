#!/usr/bin/env python3
"""Render reproducible native-core LED captures; these are output codes, not board photographs."""
from __future__ import annotations

import argparse
import json
import platform
import statistics
from pathlib import Path

from preview import NativeCore


def draw_matrix(draw, origin, pixels, size=160):
    x0, y0 = origin
    step = size / 8
    draw.rounded_rectangle((x0, y0, x0 + size, y0 + size), radius=8, fill=(6, 12, 17))
    for i, colour in enumerate(pixels):
        x, y = x0 + (i % 8 + .5) * step, y0 + (i // 8 + .5) * step
        radius = step * .32
        draw.ellipse((x - radius, y - radius, x + radius, y + radius), fill=tuple(colour))


def trace_input(tick, pattern):
    if pattern == "rest":
        return {}
    directions = ((0, 1), (1, 0), (0, -1), (-1, 0))
    x, y = directions[(tick // 300) % len(directions)]
    return {"gravity_x": x, "gravity_y": y, "shake": int(tick % 600 == 240),
            "tap": int(tick % 600 == 360), "touch": int(80 <= tick % 600 < 110),
            "touch_position": .2 if (tick // 600) % 2 == 0 else .8,
            "touch_strength": .9, "combo": int(tick % 600 == 450),
            "combo_event": int(tick % 600 == 450)}


def capture(core, scenes, seed, ticks, pattern, output, animate, frame_stride=10):
    from PIL import Image, ImageDraw, ImageFont
    output.mkdir(parents=True, exist_ok=True)
    try:
        font = ImageFont.truetype("DejaVuSans.ttf", 14)
        small = ImageFont.truetype("DejaVuSans.ttf", 11)
        heading = ImageFont.truetype("DejaVuSans.ttf", 22)
    except OSError:
        font = small = heading = ImageFont.load_default()
    columns = 4
    tile_width, tile_height = 265, 280
    sheet = Image.new("RGB", (columns * tile_width + 40,
                              ((len(scenes) + columns - 1) // columns) * tile_height + 115), (11, 17, 23))
    sd = ImageDraw.Draw(sheet)
    sd.text((25, 20), "ESPsand / Living microcosms", fill=(218, 237, 232), font=heading)
    sd.text((25, 53), f"Native C++ output codes  |  seed {seed}  |  {pattern} trace  |  tick {ticks[-1]}",
            fill=(142, 168, 174), font=small)
    report = {"source_fingerprint": core.fingerprint, "host": platform.platform(),
              "seed": str(seed), "input_pattern": pattern, "ticks": ticks,
              "animation_frame_stride": frame_stride,
              "timing_domain": "Host wall-clock samples; scheduler outliers included; not ESP32 timing",
              "catalogue": core.catalogue, "scenes": []}
    for index, scene in enumerate(scenes):
        session = core.session(scene["id"], seed)
        states, frames, durations = [], [], []
        max_load = 0
        max_population = [0] * len(core.catalogue["materials"])
        for tick in range(ticks[-1] + 1):
            if tick:
                session.step(trace_input(tick - 1, pattern))
            if tick in ticks or (animate and tick % frame_stride == 0) or tick % 60 == 0:
                snapshot = session.snapshot()
                if not snapshot["valid"]:
                    raise RuntimeError(f"{scene['name']} invalid at tick {tick}")
                load = sum(sum(pixel) for pixel in snapshot["leds"])
                if load > 4096 or load != snapshot["stats"]["frame_load"]:
                    raise RuntimeError(f"{scene['name']} output budget failure at tick {tick}: {load}")
                max_load = max(max_load, load)
                max_population = [max(a, b) for a, b in zip(max_population, snapshot["population"])]
                durations.append(snapshot["stats"]["step_us"])
                if tick in ticks:
                    states.append(snapshot)
                if animate and tick % frame_stride == 0:
                    frame = Image.new("RGB", (256, 296), (11, 17, 23))
                    fd = ImageDraw.Draw(frame)
                    fd.text((12, 8), scene.get("title", scene["name"]), font=font, fill=(218, 237, 232))
                    draw_matrix(fd, (8, 32), snapshot["leds"], 240)
                    fd.text((12, 278), f"tick {tick} / native codes / {pattern}", font=small, fill=(142, 168, 174))
                    frames.append(frame)
        final = states[-1]
        x, y = 20 + (index % columns) * tile_width, 90 + (index // columns) * tile_height
        sd.text((x + 5, y), scene.get("title", scene["name"]), fill=(218, 237, 232), font=font)
        draw_matrix(sd, (x, y + 25), final["leds"], 240)
        strip = Image.new("RGB", (len(states) * 180 + 20, 225), (11, 17, 23))
        strip_draw = ImageDraw.Draw(strip)
        for j, snap in enumerate(states):
            strip_draw.text((10 + j * 180, 8), f"tick {snap['tick']}", font=small, fill=(142, 168, 174))
            draw_matrix(strip_draw, (10 + j * 180, 32), snap["leds"])
        strip_draw.text((10, 202), scene.get("title", scene["name"]) + " / native output RGB", font=small, fill=(142, 168, 174))
        strip.save(output / (scene["name"] + "-sequence.png"))
        if frames:
            frames[0].save(output / (scene["name"] + ".gif"), save_all=True,
                           append_images=frames[1:], duration=max(20, round(1000 * frame_stride / 60)),
                           loop=0, optimize=True)
        report["scenes"].append({"id": scene["id"], "name": scene["name"], "final_hash": final["hash"],
                                  "max_sampled_load": max_load, "max_sampled_population": max_population,
                                  "median_sampled_step_us": statistics.median(durations),
                                  "final_stats": final["stats"],
                                  "snapshots": [{"tick": s["tick"], "hash": s["hash"], "leds": s["leds"],
                                                 "subpixel": s.get("subpixel"), "population": s["population"]}
                                                for s in states]})
        session.close()
        print(f"{scene['name']}: hash={final['hash']} peak_sampled_load={max_load} median_sample_us={statistics.median(durations):.2f}", flush=True)
    sheet.save(output / "anthology.png")
    (output / "capture-report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=Path(".build/captures"))
    parser.add_argument("--seed", type=int, default=0xE5007007)
    parser.add_argument("--ticks", default="0,60,180,600,1800")
    parser.add_argument("--pattern", choices=("rest", "handling"), default="handling")
    parser.add_argument("--scene", type=int, action="append")
    parser.add_argument("--animate", action="store_true")
    parser.add_argument("--frame-stride", type=int, default=10,
                        help="Logical ticks between animation frames (1..600; GIF minimum20ms)")
    args = parser.parse_args()
    core = NativeCore()
    scenes = [s for s in core.catalogue["scenes"] if args.scene is None or s["id"] in args.scene]
    ticks = sorted(set(int(x) for x in args.ticks.split(",")))
    if not scenes or not ticks or ticks[0] < 0 or ticks[-1] > 216000:
        parser.error("Choose known scenes and capture ticks in 0..216000")
    if not 1 <= args.frame_stride <= 600:
        parser.error("Animation frame stride must be in 1..600")
    capture(core, scenes, args.seed, ticks, args.pattern, args.output, args.animate, args.frame_stride)


if __name__ == "__main__":
    main()
